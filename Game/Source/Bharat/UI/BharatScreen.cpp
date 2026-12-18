// See BharatScreen.h.

#include "UI/BharatScreen.h"

#include "Backend/BharatBackendSubsystem.h"
#include "Character/BharatCharacter.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/Overlay.h"
#include "Components/SafeZone.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Dom/JsonObject.h"
#include "Economy/BharatEconomySubsystem.h"
#include "Framework/Application/SlateApplication.h"
#include "Net/BharatPlayerController.h"
#include "Net/BharatPlayerState.h"
#include "Phone/BharatPhoneTypes.h"
#include "UI/BharatUIManager.h"

TSharedRef<SWidget> UBharatScreen::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		const FBharatUI UI(*WidgetTree);
		Root = UI.Make<UBorder>();
		Root->SetBrush(UBharatUIStyle::Rounded(GetBackground(), 0.f));
		Root->SetPadding(FMargin(0.f));
		WidgetTree->RootWidget = Root;
		RedrawNow();
	}
	return Super::RebuildWidget();
}

void UBharatScreen::RedrawNow()
{
	bDirty = false;
	if (!Root || !WidgetTree)
	{
		return;
	}
	const float Offset = KeptScroll ? KeptScroll->GetScrollOffset() : 0.f;
	KeptScroll = nullptr;
	const FBharatUI UI(*WidgetTree);
	UWidget* Content = Build(UI);
	if (UsesSafeArea())
	{
		USafeZone* Safe = UI.Make<USafeZone>();
		Safe->SetContent(Content);
		Content = Safe;
	}
	if (bConfirming)
	{
		Content = UI.Stack({ Content, BuildConfirm(UI) });
	}
	Root->SetBrush(UBharatUIStyle::Rounded(GetBackground(), 0.f));
	Root->SetContent(Content);
	if (KeptScroll)
	{
		KeptScroll->SetScrollOffset(Offset);
	}
}

void UBharatScreen::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	PollClock += InDeltaTime;
	if (PollClock >= 0.25f)
	{
		PollClock = 0.f;
		Poll();
	}
	// A redraw replaces the text box and would close the on-screen keyboard, so it waits until typing stops.
	if (bDirty && !IsTyping())
	{
		RedrawNow();
	}
}

bool UBharatScreen::IsTyping() const
{
	if (!HasUserFocusedDescendants(GetOwningPlayer()))
	{
		return false;
	}
	const TSharedPtr<SWidget> Focused = FSlateApplication::Get().GetUserFocusedWidget(0);
	return Focused.IsValid() && Focused->GetType() == FName(TEXT("SEditableText"));
}

UScrollBox* UBharatScreen::MainScroll(const FBharatUI& UI, UWidget* Content)
{
	KeptScroll = UI.Scroll(Content);
	return KeptScroll;
}

void UBharatScreen::Close()
{
	if (UBharatUIManager* Manager = GetManager())
	{
		Manager->CloseScreen(this);
	}
	else
	{
		OnClosed();
		RemoveFromParent();
	}
}

UBharatUIManager* UBharatScreen::GetManager() const
{
	const ULocalPlayer* Player = GetOwningLocalPlayer();
	return Player ? Player->GetSubsystem<UBharatUIManager>() : nullptr;
}

ABharatPlayerController* UBharatScreen::GetBharatController() const
{
	return Cast<ABharatPlayerController>(GetOwningPlayer());
}

ABharatPlayerState* UBharatScreen::GetBharatPlayerState() const
{
	const APlayerController* Controller = GetOwningPlayer();
	return Controller ? Controller->GetPlayerState<ABharatPlayerState>() : nullptr;
}

ABharatCharacter* UBharatScreen::GetBharatCharacter() const
{
	const ABharatPlayerController* Controller = GetBharatController();
	return Controller ? Controller->GetBharatCharacter() : nullptr;
}

FString UBharatScreen::GetCharacterId() const
{
	const UBharatEconomySubsystem* Economy = Sub<UBharatEconomySubsystem>();
	return Economy ? Economy->GetActiveCharacterId() : FString();
}

TSharedRef<FJsonObject> UBharatScreen::CharacterPayload() const
{
	TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("character_id"), GetCharacterId());
	return Payload;
}

void UBharatScreen::AddKey(const TSharedRef<FJsonObject>& Payload)
{
	Payload->SetStringField(TEXT("idempotency_key"), BharatNewIdempotencyKey());
}

void UBharatScreen::CallRpc(const FString& RpcId, const TSharedRef<FJsonObject>& Payload, TFunction<void(const FJsonObject&)> OnOk)
{
	UBharatBackendSubsystem* Backend = Sub<UBharatBackendSubsystem>();
	if (!Backend || !Backend->IsSignedIn())
	{
		SetStatus(BharatText::Reason(TEXT("not_connected")), true);
		return;
	}
	++Pending;
	SetStatus(FText::GetEmpty(), false);
	Backend->CallRpc(RpcId, Payload, FBharatRpcComplete::CreateWeakLambda(this, [this, OnOk = MoveTemp(OnOk)](const FBharatRpcResult& Result)
	{
		Pending = FMath::Max(0, Pending - 1);
		if (Result.bOk && Result.Payload.IsValid())
		{
			// Most money calls return the new wallet; the server's figure replaces the old one.
			if (UBharatEconomySubsystem* Economy = Sub<UBharatEconomySubsystem>())
			{
				Economy->ApplyWalletFromResponse(Result.Payload);
			}
			if (OnOk)
			{
				OnOk(*Result.Payload);
			}
		}
		else
		{
			SetStatus(BharatText::Reason(Result.Reason), true);
		}
		Redraw();
	}));
}

void UBharatScreen::SetStatus(const FText& Text, bool bError)
{
	Status = Text;
	bStatusError = bError;
	Redraw();
}

UWidget* UBharatScreen::StatusLine(const FBharatUI& UI) const
{
	if (Status.IsEmpty() && Pending == 0)
	{
		return nullptr;
	}
	if (Status.IsEmpty())
	{
		return UI.Para(BharatText::Get(TEXT("Common.Loading")));
	}
	return UI.Row({
		FBharatItem(UI.Icon(bStatusError ? EBharatShape::Triangle : EBharatShape::Circle, bStatusError ? EBharatUIColour::Siren : EBharatUIColour::Teal, 14.f), 0.f, HAlign_Center, VAlign_Center),
		FBharatItem(UI.Para(Status, EBharatUIColour::Paper), 1.f, HAlign_Fill, VAlign_Center) });
}

void UBharatScreen::Confirm(const FText& Title, const FText& Body, const FText& Yes, TFunction<void()> OnYes)
{
	bConfirming = true;
	ConfirmTitle = Title;
	ConfirmBody = Body;
	ConfirmYes = Yes;
	ConfirmAction = MoveTemp(OnYes);
	Redraw();
}

UWidget* UBharatScreen::BuildConfirm(const FBharatUI& UI)
{
	auto Finish = [this](bool bYes)
	{
		const TFunction<void()> Action = MoveTemp(ConfirmAction);
		ConfirmAction = nullptr;
		bConfirming = false;
		Redraw();
		if (bYes && Action)
		{
			Action();
		}
	};
	UWidget* Card = UI.Sized(UI.Box(UI.Column({
		UI.Heading(ConfirmTitle, 26.f),
		UI.Para(ConfirmBody),
		UI.Row({ FBharatItem(UI.Button(BharatText::Get(TEXT("Common.Cancel")), [Finish]() { Finish(false); }), 1.f),
			FBharatItem(UI.Button(ConfirmYes, [Finish]() { Finish(true); }, EBharatButtonStyle::Primary), 1.f) }) }, 12.f),
		EBharatUIColour::Card, 14.f, FMargin(18.f), EBharatUIColour::Line, 1.f), 360.f);
	UBorder* Shade = UI.Box(UI.Stack({ FBharatItem(Card, 0.f, HAlign_Center, VAlign_Center) }), EBharatUIColour::HudShade, 0.f, FMargin(0.f));
	return Shade;
}

UWidget* UBharatAppScreen::Build(const FBharatUI& UI)
{
	const FString Name = GetAppName().ToString();
	const FString HelpKey = FString::Printf(TEXT("App.%s.Help"), *Name);
	TArray<FBharatItem> Header;
	Header.Add(FBharatItem(UI.Heading(BharatText::Get(FString::Printf(TEXT("App.%s.Title"), *Name)), 30.f), 0.f, HAlign_Left, VAlign_Center));
	Header.Add(FBharatItem(BharatText::Has(HelpKey) ? UI.Small(BharatText::Get(HelpKey)) : UI.Space(1.f), 1.f, HAlign_Fill, VAlign_Center));
	Header.Add(FBharatItem(BuildHeader(UI), 0.f, HAlign_Right, VAlign_Center));
	if (GoesBackToPhone())
	{
		Header.Add(FBharatItem(UI.IconButton(EBharatShape::Phone, [this]()
		{
			UBharatUIManager* Manager = GetManager();
			Close();
			if (Manager)
			{
				Manager->OpenPhone();
			}
		}), 0.f, HAlign_Right, VAlign_Center));
	}
	Header.Add(FBharatItem(UI.IconButton(EBharatShape::Cross, [this]() { Close(); }), 0.f, HAlign_Right, VAlign_Center));
	return UI.Box(UI.Column({ UI.Row(Header, 12.f), StatusLine(UI), FBharatItem(BuildApp(UI), 1.f) }, 10.f), EBharatUIColour::Clear, 0.f, FMargin(20.f, 12.f));
}
