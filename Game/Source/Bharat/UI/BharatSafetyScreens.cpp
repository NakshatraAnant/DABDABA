// See BharatSafetyScreens.h.

#include "UI/BharatSafetyScreens.h"

#include "Character/BharatCharacter.h"
#include "Core/BharatContentSubsystem.h"
#include "Law/BharatArrestComponent.h"
#include "Net/BharatPlayerController.h"
#include "Net/BharatPlayerState.h"
#include "Social/BharatChatSubsystem.h"
#include "Social/BharatEmoteComponent.h"
#include "Social/BharatSafetySubsystem.h"
#include "Social/BharatSocialTypes.h"
#include "UI/BharatUIManager.h"

void UBharatReportScreen::ParseTarget(const FString& Target, FString& OutUserId, FString& OutName)
{
	if (!Target.Split(TEXT("|"), &OutUserId, &OutName))
	{
		OutUserId = Target;
		OutName.Reset();
	}
}

void UBharatReportScreen::OnShown()
{
	Chosen = NAME_None;
	Details.Reset();
	bSending = false;
	bSent = false;
	if (UBharatSafetySubsystem* Safety = Sub<UBharatSafetySubsystem>())
	{
		Safety->OnActionDone.AddUniqueDynamic(this, &UBharatReportScreen::HandleDone);
	}
}

void UBharatReportScreen::OnClosed()
{
	if (UBharatSafetySubsystem* Safety = Sub<UBharatSafetySubsystem>())
	{
		Safety->OnActionDone.RemoveAll(this);
	}
}

void UBharatReportScreen::HandleDone(FName Action, bool bOk, const FString& Reason)
{
	if (Action != TEXT("report"))
	{
		return;
	}
	bSending = false;
	bSent = bOk;
	SetStatus(bOk ? BharatText::Get(TEXT("Report.Sent")) : BharatText::Reason(Reason), !bOk);
	Redraw();
}

UWidget* UBharatReportScreen::BuildApp(const FBharatUI& UI)
{
	FString UserId;
	FString Name;
	ParseTarget(Argument, UserId, Name);
	UBharatSafetySubsystem* Safety = Sub<UBharatSafetySubsystem>();
	TArray<FBharatItem> Left = { UI.Heading(FText::FromString(Name), 26.f) };
	if (Safety)
	{
		auto Switch = [this, &UI, UserId](const TCHAR* Key, bool bOn, void (UBharatSafetySubsystem::*Set)(const FString&, bool))
		{
			return UI.Toggle(BharatText::Get(Key), bOn, [this, UserId, Set](bool bNow)
			{
				if (UBharatSafetySubsystem* Each = Sub<UBharatSafetySubsystem>())
				{
					(Each->*Set)(UserId, bNow);
				}
				Redraw();
			});
		};
		Left.Add(Switch(TEXT("Report.MuteText"), Safety->IsTextMuted(UserId), &UBharatSafetySubsystem::SetTextMuted));
		Left.Add(Switch(TEXT("Report.MuteVoice"), Safety->IsVoiceMuted(UserId), &UBharatSafetySubsystem::SetVoiceMuted));
		Left.Add(Switch(TEXT("Report.Block"), Safety->IsBlocked(UserId), &UBharatSafetySubsystem::SetBlocked));
	}
	Left.Add(UI.Small(BharatText::Get(TEXT("Report.BlockNote"))));
	TArray<FBharatItem> Right;
	if (bSent)
	{
		Right.Add(UI.Para(BharatText::Get(TEXT("Report.Thanks")), EBharatUIColour::Paper, 16.f));
		Right.Add(UI.Button(BharatText::Get(TEXT("Common.Close")), [this]() { Close(); }, EBharatButtonStyle::Primary));
	}
	else
	{
		TArray<UWidget*> Reasons;
		for (const FName Each : UBharatSafetySubsystem::GetReportReasons())
		{
			Reasons.Add(UI.Button(BharatText::Get(TEXT("Report.Reason.") + Each.ToString()), [this, Each]() { Chosen = Each; Redraw(); }, Each == Chosen ? EBharatButtonStyle::Selected : EBharatButtonStyle::Outline));
		}
		Right.Add(UI.Section(BharatText::Get(TEXT("Report.Why"))));
		Right.Add(UI.Wrap(Reasons, 6.f));
		Right.Add(UI.Input(BharatText::Get(TEXT("Report.Details")), Details, [this](const FString& Text) { Details = Text; }, 1000));
		// Says what is sent before it is sent (DPDP notice).
		Right.Add(UI.Small(BharatText::Get(TEXT("Report.ClipNote"))));
		Right.Add(UI.Button(BharatText::Get(bSending ? TEXT("Report.Sending") : TEXT("Report.Send")), [this, UserId]()
		{
			if (UBharatSafetySubsystem* Each = Sub<UBharatSafetySubsystem>())
			{
				bSending = true;
				Redraw();
				Each->ReportPlayer(UserId, Chosen, Details);
			}
		}, EBharatButtonStyle::Danger, 44.f, !Chosen.IsNone() && !bSending));
	}
	return UI.Row({ FBharatItem(UI.Scroll(UI.Column(Left)), 1.f), FBharatItem(MainScroll(UI, UI.Column(Right)), 1.8f) }, 20.f);
}

void UBharatModerationScreen::OnShown()
{
	if (UBharatSafetySubsystem* Safety = Sub<UBharatSafetySubsystem>())
	{
		Safety->OnActionDone.AddUniqueDynamic(this, &UBharatModerationScreen::HandleDone);
		Safety->RefreshModQueue();
	}
}

void UBharatModerationScreen::OnClosed()
{
	if (UBharatSafetySubsystem* Safety = Sub<UBharatSafetySubsystem>())
	{
		Safety->OnActionDone.RemoveAll(this);
	}
}

void UBharatModerationScreen::HandleDone(FName Action, bool bOk, const FString& InReason)
{
	if (!bOk)
	{
		SetStatus(BharatText::Reason(InReason), true);
	}
	else if (Action == TEXT("mod_action"))
	{
		SetStatus(BharatText::Get(TEXT("Mod.Done")), false);
		Selected.Reset();
		Reason.Reset();
		if (UBharatSafetySubsystem* Safety = Sub<UBharatSafetySubsystem>())
		{
			Safety->RefreshModQueue();
		}
	}
	Redraw();
}

UWidget* UBharatModerationScreen::BuildApp(const FBharatUI& UI)
{
	const ABharatPlayerState* State = GetBharatPlayerState();
	UBharatSafetySubsystem* Safety = Sub<UBharatSafetySubsystem>();
	if (!State || !State->GetProfile().bIsModerator || !Safety)
	{
		return UI.Para(BharatText::Reason(TEXT("not_moderator")));
	}
	TArray<FBharatItem> Queue;
	const FBharatModReport* Open = nullptr;
	for (const FBharatModReport& Report : Safety->GetModQueue())
	{
		const FString Id = Report.Id;
		Open = Id == Selected ? &Report : Open;
		Queue.Add(UI.Tappable(UI.Column({
			UI.Text(BharatText::Get(TEXT("Report.Reason.") + Report.Reason), 15.f, EBharatUIColour::Paper, true),
			UI.Small(BharatText::Format(TEXT("Mod.Counts"), Report.ReportsAgainstTarget, Report.TargetStrikes)),
			UI.Small(Report.bAppSuspicious ? BharatText::Get(TEXT("Mod.AppSuspicious")) : FText::GetEmpty()) }, 1.f),
			[this, Id]() { Selected = Id; Redraw(); }, Id == Selected ? EBharatButtonStyle::Selected : EBharatButtonStyle::Row));
	}
	if (Queue.Num() == 0)
	{
		Queue.Add(UI.Para(BharatText::Get(TEXT("Mod.Empty"))));
	}
	TArray<FBharatItem> Detail;
	if (Open)
	{
		Detail.Add(UI.Para(FText::FromString(Open->Details), EBharatUIColour::Paper));
		Detail.Add(UI.Section(BharatText::Get(TEXT("Mod.Chat"))));
		// These lines came from the reporter's phone, so they are a claim and not proof.
		Detail.Add(UI.Small(BharatText::Get(TEXT("Mod.ChatIsClaim")), EBharatUIColour::Saffron));
		Detail.Add(UI.Para(FText::FromString(Open->ChatExcerpt)));
		Detail.Add(UI.Small(Open->ClipUri.IsEmpty() ? BharatText::Get(TEXT("Mod.NoClip")) : BharatText::Format(TEXT("Mod.Clip"), FText::FromString(Open->ClipUri))));
		Detail.Add(UI.Input(BharatText::Get(TEXT("Mod.ReasonHint")), Reason, [this](const FString& Text) { Reason = Text; }, 500));
		TArray<UWidget*> Actions;
		const FString ReportId = Open->Id;
		const FString Target = Open->TargetUserId;
		for (const FName Action : UBharatSafetySubsystem::GetModActions())
		{
			const FText Label = BharatText::Get(TEXT("Mod.Do.") + Action.ToString());
			Actions.Add(UI.Button(Label, [this, ReportId, Target, Action, Label]()
			{
				if (Reason.TrimStartAndEnd().IsEmpty())
				{
					SetStatus(BharatText::Get(TEXT("Mod.NeedReason")), true);
					return;
				}
				Confirm(Label, FText::FromString(Reason), Label, [this, ReportId, Target, Action]()
				{
					if (UBharatSafetySubsystem* Each = Sub<UBharatSafetySubsystem>())
					{
						Each->ModAction(ReportId, Target, Action, Reason);
					}
				});
			}, Action.ToString().Contains(TEXT("_ban")) ? EBharatButtonStyle::Danger : EBharatButtonStyle::Outline));
		}
		Detail.Add(UI.Wrap(Actions, 6.f));
	}
	else
	{
		Detail.Add(UI.Para(BharatText::Get(TEXT("Mod.Pick"))));
	}
	return UI.Row({ FBharatItem(UI.Scroll(UI.Column(Queue, 6.f)), 1.f), FBharatItem(MainScroll(UI, UI.Column(Detail)), 1.8f) }, 18.f);
}

FVector2D UBharatEmoteWheel::SlotOffset(int32 Place, double Radius)
{
	const double Angle = UE_DOUBLE_TWO_PI * Place / PerPage;
	// Wider than tall: names are long and phones are short.
	return FVector2D(FMath::Sin(Angle) * Radius * 1.45, -FMath::Cos(Angle) * Radius);
}

UWidget* UBharatEmoteWheel::Build(const FBharatUI& UI)
{
	UCanvasPanel* Panel = UI.Panel();
	FBharatUI::PlaceFull(Panel, UI.Tappable(UI.Box(nullptr, EBharatUIColour::Clear, 0.f), [this]() { Close(); }, EBharatButtonStyle::Bare, FMargin(0.f), 0.f), 0);
	auto Emotes = [this]() { const APlayerState* State = GetBharatPlayerState(); const APawn* Pawn = GetBharatCharacter();
		UBharatEmoteComponent* Found = Pawn ? Pawn->FindComponentByClass<UBharatEmoteComponent>() : nullptr;
		return Found ? Found : State ? State->FindComponentByClass<UBharatEmoteComponent>() : nullptr; };
	const UBharatEmoteComponent* Component = Emotes();
	const TArray<FString> Loadout = Component ? Component->GetLoadout() : TArray<FString>();
	const UBharatContentSubsystem* Content = Sub<UBharatContentSubsystem>();
	const FVector2D Middle(0.5, 0.5);
	const int32 Pages = PageCount(Loadout.Num());
	Page = FMath::Clamp(Page, 0, Pages - 1);
	for (int32 Place = 0; Place < PerPage; ++Place)
	{
		const int32 Index = Page * PerPage + Place;
		if (!Loadout.IsValidIndex(Index) || Loadout[Index].IsEmpty())
		{
			continue;
		}
		const FName Id(*Loadout[Index]);
		const FString NameKey = TEXT("Emote.Name.") + Id.ToString();
		const FBharatEmoteRow* Row = Content ? Content->FindRow<FBharatEmoteRow>(TEXT("Emotes"), Id) : nullptr;
		const FText Label = BharatText::Has(NameKey) ? BharatText::Get(NameKey) : Row ? FText::FromString(Row->DisplayName) : FText::FromName(Id);
		FBharatUI::Place(Panel, UI.Button(Label, [this, Emotes, Id]()
		{
			FName Reason;
			UBharatEmoteComponent* Each = Emotes();
			if (Each && Each->PlayEmote(Id, Reason))
			{
				Close();
			}
			else
			{
				SetStatus(Reason.IsNone() ? BharatText::Reason(TEXT("not_connected")) : BharatText::Get(Reason), true);
				Redraw();
			}
		}, EBharatButtonStyle::Hud), Middle, Middle, SlotOffset(Place, 120.0), FVector2D(128, 46), 2);
	}
	UWidget* Centre = UI.Column({
		FBharatItem(UI.Text(BharatText::Format(TEXT("Emote.Page"), Page + 1, Pages), 14.f, EBharatUIColour::Paper, true), 0.f, HAlign_Center),
		UI.Row({ UI.Button(BharatText::Get(TEXT("Emote.Previous")), [this, Pages]() { Page = (Page + Pages - 1) % Pages; Redraw(); }, EBharatButtonStyle::Hud),
			UI.Button(BharatText::Get(TEXT("Emote.Next")), [this, Pages]() { Page = (Page + 1) % Pages; Redraw(); }, EBharatButtonStyle::Hud) }),
		FBharatItem(StatusLine(UI), 0.f, HAlign_Center) }, 4.f);
	FBharatUI::Place(Panel, Centre, Middle, Middle, FVector2D::ZeroVector, FVector2D::ZeroVector, 3);

	// Going quietly: an officer needs a suspect who has stopped resisting.
	const UBharatArrestComponent* Arrest = UBharatArrestComponent::Get(GetBharatCharacter());
	TArray<FBharatItem> Side = { UI.Button(BharatText::Get(Arrest && Arrest->IsHandsUp() ? TEXT("Emote.HandsDown") : TEXT("Emote.HandsUp")), [this]()
	{
		if (UBharatArrestComponent* Each = UBharatArrestComponent::Get(GetBharatCharacter()))
		{
			Each->ServerSetHandsUp(!Each->IsHandsUp());
			Close();
		}
	}, EBharatButtonStyle::Hud) };
	for (const FName Key : UBharatChatSubsystem::GetQuickPhraseKeys())
	{
		Side.Add(UI.Button(BharatText::Get(Key), [this, Key]()
		{
			if (UBharatChatSubsystem* Chat = Sub<UBharatChatSubsystem>())
			{
				const EBharatChatSendResult Result = Chat->Send(EBharatChatKind::Zone, BharatText::Get(Key).ToString());
				if (Result == EBharatChatSendResult::Sent)
				{
					Close();
					return;
				}
				SetStatus(BharatText::Get(TEXT("Chat.Error.") + StaticEnum<EBharatChatSendResult>()->GetNameStringByValue(static_cast<int64>(Result))), true);
				Redraw();
			}
		}, EBharatButtonStyle::Hud));
	}
	FBharatUI::Place(Panel, UI.Sized(UI.Scroll(UI.Column(Side, 6.f)), 170.f, 330.f), FVector2D(0, 0.5), FVector2D(0, 0.5), FVector2D(24, 0), FVector2D::ZeroVector, 2);
	return Panel;
}
