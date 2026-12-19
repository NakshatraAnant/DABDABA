// See DabdabaScreen.h.

#include "UI/DabdabaScreen.h"

#include "Backend/DabdabaBackendSubsystem.h"
#include "Character/DabdabaCharacter.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/Overlay.h"
#include "Components/SafeZone.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Dom/JsonObject.h"
#include "Economy/DabdabaEconomySubsystem.h"
#include "Framework/Application/SlateApplication.h"
#include "Net/DabdabaPlayerController.h"
#include "Net/DabdabaPlayerState.h"
#include "Phone/DabdabaPhoneTypes.h"
#include "UI/DabdabaUIManager.h"

TSharedRef<SWidget> UDabdabaScreen::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		const FDabdabaUI UI(*WidgetTree);
		Root = UI.Make<UBorder>();
		Root->SetBrush(UDabdabaUIStyle::Rounded(GetBackground(), 0.f));
		Root->SetPadding(FMargin(0.f));
		WidgetTree->RootWidget = Root;
		RedrawNow();
	}
	return Super::RebuildWidget();
}

void UDabdabaScreen::RedrawNow()
{
	bDirty = false;
	if (!Root || !WidgetTree)
	{
		return;
	}
	const float Offset = KeptScroll ? KeptScroll->GetScrollOffset() : 0.f;
	KeptScroll = nullptr;
	const FDabdabaUI UI(*WidgetTree);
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
	Root->SetBrush(UDabdabaUIStyle::Rounded(GetBackground(), 0.f));
	Root->SetContent(Content);
	if (KeptScroll)
	{
		KeptScroll->SetScrollOffset(Offset);
	}
}

void UDabdabaScreen::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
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

bool UDabdabaScreen::IsTyping() const
{
	if (!HasUserFocusedDescendants(GetOwningPlayer()))
	{
		return false;
	}
	const TSharedPtr<SWidget> Focused = FSlateApplication::Get().GetUserFocusedWidget(0);
	return Focused.IsValid() && Focused->GetType() == FName(TEXT("SEditableText"));
}

UScrollBox* UDabdabaScreen::MainScroll(const FDabdabaUI& UI, UWidget* Content)
{
	KeptScroll = UI.Scroll(Content);
	return KeptScroll;
}

void UDabdabaScreen::Close()
{
	if (UDabdabaUIManager* Manager = GetManager())
	{
		Manager->CloseScreen(this);
	}
	else
	{
		OnClosed();
		RemoveFromParent();
	}
}

UDabdabaUIManager* UDabdabaScreen::GetManager() const
{
	const ULocalPlayer* Player = GetOwningLocalPlayer();
	return Player ? Player->GetSubsystem<UDabdabaUIManager>() : nullptr;
}

ADabdabaPlayerController* UDabdabaScreen::GetDabdabaController() const
{
	return Cast<ADabdabaPlayerController>(GetOwningPlayer());
}

ADabdabaPlayerState* UDabdabaScreen::GetDabdabaPlayerState() const
{
	const APlayerController* Controller = GetOwningPlayer();
	return Controller ? Controller->GetPlayerState<ADabdabaPlayerState>() : nullptr;
}

ADabdabaCharacter* UDabdabaScreen::GetDabdabaCharacter() const
{
	const ADabdabaPlayerController* Controller = GetDabdabaController();
	return Controller ? Controller->GetDabdabaCharacter() : nullptr;
}

FString UDabdabaScreen::GetCharacterId() const
{
	const UDabdabaEconomySubsystem* Economy = Sub<UDabdabaEconomySubsystem>();
	return Economy ? Economy->GetActiveCharacterId() : FString();
}

TSharedRef<FJsonObject> UDabdabaScreen::CharacterPayload() const
{
	TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("character_id"), GetCharacterId());
	return Payload;
}

void UDabdabaScreen::AddKey(const TSharedRef<FJsonObject>& Payload)
{
	Payload->SetStringField(TEXT("idempotency_key"), DabdabaNewIdempotencyKey());
}

void UDabdabaScreen::CallRpc(const FString& RpcId, const TSharedRef<FJsonObject>& Payload, TFunction<void(const FJsonObject&)> OnOk)
{
	UDabdabaBackendSubsystem* Backend = Sub<UDabdabaBackendSubsystem>();
	if (!Backend || !Backend->IsSignedIn())
	{
		SetStatus(DabdabaText::Reason(TEXT("not_connected")), true);
		return;
	}
	++Pending;
	SetStatus(FText::GetEmpty(), false);
	Backend->CallRpc(RpcId, Payload, FDabdabaRpcComplete::CreateWeakLambda(this, [this, OnOk = MoveTemp(OnOk)](const FDabdabaRpcResult& Result)
	{
		Pending = FMath::Max(0, Pending - 1);
		if (Result.bOk && Result.Payload.IsValid())
		{
			// Most money calls return the new wallet; the server's figure replaces the old one.
			if (UDabdabaEconomySubsystem* Economy = Sub<UDabdabaEconomySubsystem>())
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
			SetStatus(DabdabaText::Reason(Result.Reason), true);
		}
		Redraw();
	}));
}

void UDabdabaScreen::SetStatus(const FText& Text, bool bError)
{
	Status = Text;
	bStatusError = bError;
	Redraw();
}

UWidget* UDabdabaScreen::StatusLine(const FDabdabaUI& UI) const
{
	if (Status.IsEmpty() && Pending == 0)
	{
		return nullptr;
	}
	if (Status.IsEmpty())
	{
		return UI.Para(DabdabaText::Get(TEXT("Common.Loading")));
	}
	return UI.Row({
		FDabdabaItem(UI.Icon(bStatusError ? EDabdabaShape::Triangle : EDabdabaShape::Circle, bStatusError ? EDabdabaUIColour::Siren : EDabdabaUIColour::Teal, 14.f), 0.f, HAlign_Center, VAlign_Center),
		FDabdabaItem(UI.Para(Status, EDabdabaUIColour::Paper), 1.f, HAlign_Fill, VAlign_Center) });
}

void UDabdabaScreen::Confirm(const FText& Title, const FText& Body, const FText& Yes, TFunction<void()> OnYes)
{
	bConfirming = true;
	ConfirmTitle = Title;
	ConfirmBody = Body;
	ConfirmYes = Yes;
	ConfirmAction = MoveTemp(OnYes);
	Redraw();
}

UWidget* UDabdabaScreen::BuildConfirm(const FDabdabaUI& UI)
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
		UI.Row({ FDabdabaItem(UI.Button(DabdabaText::Get(TEXT("Common.Cancel")), [Finish]() { Finish(false); }), 1.f),
			FDabdabaItem(UI.Button(ConfirmYes, [Finish]() { Finish(true); }, EDabdabaButtonStyle::Primary), 1.f) }) }, 12.f),
		EDabdabaUIColour::Card, 14.f, FMargin(18.f), EDabdabaUIColour::Line, 1.f), 360.f);
	UBorder* Shade = UI.Box(UI.Stack({ FDabdabaItem(Card, 0.f, HAlign_Center, VAlign_Center) }), EDabdabaUIColour::HudShade, 0.f, FMargin(0.f));
	return Shade;
}

UWidget* UDabdabaAppScreen::Build(const FDabdabaUI& UI)
{
	const FString Name = GetAppName().ToString();
	const FString HelpKey = FString::Printf(TEXT("App.%s.Help"), *Name);
	TArray<FDabdabaItem> Header;
	Header.Add(FDabdabaItem(UI.Heading(DabdabaText::Get(FString::Printf(TEXT("App.%s.Title"), *Name)), 30.f), 0.f, HAlign_Left, VAlign_Center));
	Header.Add(FDabdabaItem(DabdabaText::Has(HelpKey) ? UI.Small(DabdabaText::Get(HelpKey)) : UI.Space(1.f), 1.f, HAlign_Fill, VAlign_Center));
	Header.Add(FDabdabaItem(BuildHeader(UI), 0.f, HAlign_Right, VAlign_Center));
	if (GoesBackToPhone())
	{
		Header.Add(FDabdabaItem(UI.IconButton(EDabdabaShape::Phone, [this]()
		{
			UDabdabaUIManager* Manager = GetManager();
			Close();
			if (Manager)
			{
				Manager->OpenPhone();
			}
		}), 0.f, HAlign_Right, VAlign_Center));
	}
	Header.Add(FDabdabaItem(UI.IconButton(EDabdabaShape::Cross, [this]() { Close(); }), 0.f, HAlign_Right, VAlign_Center));
	return UI.Box(UI.Column({ UI.Row(Header, 12.f), StatusLine(UI), FDabdabaItem(BuildApp(UI), 1.f) }, 10.f), EDabdabaUIColour::Clear, 0.f, FMargin(20.f, 12.f));
}
