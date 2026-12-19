// See DabdabaSafetyScreens.h.

#include "UI/DabdabaSafetyScreens.h"

#include "Character/DabdabaCharacter.h"
#include "Core/DabdabaContentSubsystem.h"
#include "Law/DabdabaArrestComponent.h"
#include "Net/DabdabaPlayerController.h"
#include "Net/DabdabaPlayerState.h"
#include "Social/DabdabaChatSubsystem.h"
#include "Social/DabdabaEmoteComponent.h"
#include "Social/DabdabaSafetySubsystem.h"
#include "Social/DabdabaSocialTypes.h"
#include "UI/DabdabaUIManager.h"

void UDabdabaReportScreen::ParseTarget(const FString& Target, FString& OutUserId, FString& OutName)
{
	if (!Target.Split(TEXT("|"), &OutUserId, &OutName))
	{
		OutUserId = Target;
		OutName.Reset();
	}
}

void UDabdabaReportScreen::OnShown()
{
	Chosen = NAME_None;
	Details.Reset();
	bSending = false;
	bSent = false;
	if (UDabdabaSafetySubsystem* Safety = Sub<UDabdabaSafetySubsystem>())
	{
		Safety->OnActionDone.AddUniqueDynamic(this, &UDabdabaReportScreen::HandleDone);
	}
}

void UDabdabaReportScreen::OnClosed()
{
	if (UDabdabaSafetySubsystem* Safety = Sub<UDabdabaSafetySubsystem>())
	{
		Safety->OnActionDone.RemoveAll(this);
	}
}

void UDabdabaReportScreen::HandleDone(FName Action, bool bOk, const FString& Reason)
{
	if (Action != TEXT("report"))
	{
		return;
	}
	bSending = false;
	bSent = bOk;
	SetStatus(bOk ? DabdabaText::Get(TEXT("Report.Sent")) : DabdabaText::Reason(Reason), !bOk);
	Redraw();
}

UWidget* UDabdabaReportScreen::BuildApp(const FDabdabaUI& UI)
{
	FString UserId;
	FString Name;
	ParseTarget(Argument, UserId, Name);
	UDabdabaSafetySubsystem* Safety = Sub<UDabdabaSafetySubsystem>();
	TArray<FDabdabaItem> Left = { UI.Heading(FText::FromString(Name), 26.f) };
	if (Safety)
	{
		auto Switch = [this, &UI, UserId](const TCHAR* Key, bool bOn, void (UDabdabaSafetySubsystem::*Set)(const FString&, bool))
		{
			return UI.Toggle(DabdabaText::Get(Key), bOn, [this, UserId, Set](bool bNow)
			{
				if (UDabdabaSafetySubsystem* Each = Sub<UDabdabaSafetySubsystem>())
				{
					(Each->*Set)(UserId, bNow);
				}
				Redraw();
			});
		};
		Left.Add(Switch(TEXT("Report.MuteText"), Safety->IsTextMuted(UserId), &UDabdabaSafetySubsystem::SetTextMuted));
		Left.Add(Switch(TEXT("Report.MuteVoice"), Safety->IsVoiceMuted(UserId), &UDabdabaSafetySubsystem::SetVoiceMuted));
		Left.Add(Switch(TEXT("Report.Block"), Safety->IsBlocked(UserId), &UDabdabaSafetySubsystem::SetBlocked));
	}
	Left.Add(UI.Small(DabdabaText::Get(TEXT("Report.BlockNote"))));
	TArray<FDabdabaItem> Right;
	if (bSent)
	{
		Right.Add(UI.Para(DabdabaText::Get(TEXT("Report.Thanks")), EDabdabaUIColour::Paper, 16.f));
		Right.Add(UI.Button(DabdabaText::Get(TEXT("Common.Close")), [this]() { Close(); }, EDabdabaButtonStyle::Primary));
	}
	else
	{
		TArray<UWidget*> Reasons;
		for (const FName Each : UDabdabaSafetySubsystem::GetReportReasons())
		{
			Reasons.Add(UI.Button(DabdabaText::Get(TEXT("Report.Reason.") + Each.ToString()), [this, Each]() { Chosen = Each; Redraw(); }, Each == Chosen ? EDabdabaButtonStyle::Selected : EDabdabaButtonStyle::Outline));
		}
		Right.Add(UI.Section(DabdabaText::Get(TEXT("Report.Why"))));
		Right.Add(UI.Wrap(Reasons, 6.f));
		Right.Add(UI.Input(DabdabaText::Get(TEXT("Report.Details")), Details, [this](const FString& Text) { Details = Text; }, 1000));
		// Says what is sent before it is sent (DPDP notice).
		Right.Add(UI.Small(DabdabaText::Get(TEXT("Report.ClipNote"))));
		Right.Add(UI.Button(DabdabaText::Get(bSending ? TEXT("Report.Sending") : TEXT("Report.Send")), [this, UserId]()
		{
			if (UDabdabaSafetySubsystem* Each = Sub<UDabdabaSafetySubsystem>())
			{
				bSending = true;
				Redraw();
				Each->ReportPlayer(UserId, Chosen, Details);
			}
		}, EDabdabaButtonStyle::Danger, 44.f, !Chosen.IsNone() && !bSending));
	}
	return UI.Row({ FDabdabaItem(UI.Scroll(UI.Column(Left)), 1.f), FDabdabaItem(MainScroll(UI, UI.Column(Right)), 1.8f) }, 20.f);
}

void UDabdabaModerationScreen::OnShown()
{
	if (UDabdabaSafetySubsystem* Safety = Sub<UDabdabaSafetySubsystem>())
	{
		Safety->OnActionDone.AddUniqueDynamic(this, &UDabdabaModerationScreen::HandleDone);
		Safety->RefreshModQueue();
	}
}

void UDabdabaModerationScreen::OnClosed()
{
	if (UDabdabaSafetySubsystem* Safety = Sub<UDabdabaSafetySubsystem>())
	{
		Safety->OnActionDone.RemoveAll(this);
	}
}

void UDabdabaModerationScreen::HandleDone(FName Action, bool bOk, const FString& InReason)
{
	if (!bOk)
	{
		SetStatus(DabdabaText::Reason(InReason), true);
	}
	else if (Action == TEXT("mod_action"))
	{
		SetStatus(DabdabaText::Get(TEXT("Mod.Done")), false);
		Selected.Reset();
		Reason.Reset();
		if (UDabdabaSafetySubsystem* Safety = Sub<UDabdabaSafetySubsystem>())
		{
			Safety->RefreshModQueue();
		}
	}
	Redraw();
}

UWidget* UDabdabaModerationScreen::BuildApp(const FDabdabaUI& UI)
{
	const ADabdabaPlayerState* State = GetDabdabaPlayerState();
	UDabdabaSafetySubsystem* Safety = Sub<UDabdabaSafetySubsystem>();
	if (!State || !State->GetProfile().bIsModerator || !Safety)
	{
		return UI.Para(DabdabaText::Reason(TEXT("not_moderator")));
	}
	TArray<FDabdabaItem> Queue;
	const FDabdabaModReport* Open = nullptr;
	for (const FDabdabaModReport& Report : Safety->GetModQueue())
	{
		const FString Id = Report.Id;
		Open = Id == Selected ? &Report : Open;
		Queue.Add(UI.Tappable(UI.Column({
			UI.Text(DabdabaText::Get(TEXT("Report.Reason.") + Report.Reason), 15.f, EDabdabaUIColour::Paper, true),
			UI.Small(DabdabaText::Format(TEXT("Mod.Counts"), Report.ReportsAgainstTarget, Report.TargetStrikes)),
			UI.Small(Report.bAppSuspicious ? DabdabaText::Get(TEXT("Mod.AppSuspicious")) : FText::GetEmpty()) }, 1.f),
			[this, Id]() { Selected = Id; Redraw(); }, Id == Selected ? EDabdabaButtonStyle::Selected : EDabdabaButtonStyle::Row));
	}
	if (Queue.Num() == 0)
	{
		Queue.Add(UI.Para(DabdabaText::Get(TEXT("Mod.Empty"))));
	}
	TArray<FDabdabaItem> Detail;
	if (Open)
	{
		Detail.Add(UI.Para(FText::FromString(Open->Details), EDabdabaUIColour::Paper));
		Detail.Add(UI.Section(DabdabaText::Get(TEXT("Mod.Chat"))));
		// These lines came from the reporter's phone, so they are a claim and not proof.
		Detail.Add(UI.Small(DabdabaText::Get(TEXT("Mod.ChatIsClaim")), EDabdabaUIColour::Saffron));
		Detail.Add(UI.Para(FText::FromString(Open->ChatExcerpt)));
		Detail.Add(UI.Small(Open->ClipUri.IsEmpty() ? DabdabaText::Get(TEXT("Mod.NoClip")) : DabdabaText::Format(TEXT("Mod.Clip"), FText::FromString(Open->ClipUri))));
		Detail.Add(UI.Input(DabdabaText::Get(TEXT("Mod.ReasonHint")), Reason, [this](const FString& Text) { Reason = Text; }, 500));
		TArray<UWidget*> Actions;
		const FString ReportId = Open->Id;
		const FString Target = Open->TargetUserId;
		for (const FName Action : UDabdabaSafetySubsystem::GetModActions())
		{
			const FText Label = DabdabaText::Get(TEXT("Mod.Do.") + Action.ToString());
			Actions.Add(UI.Button(Label, [this, ReportId, Target, Action, Label]()
			{
				if (Reason.TrimStartAndEnd().IsEmpty())
				{
					SetStatus(DabdabaText::Get(TEXT("Mod.NeedReason")), true);
					return;
				}
				Confirm(Label, FText::FromString(Reason), Label, [this, ReportId, Target, Action]()
				{
					if (UDabdabaSafetySubsystem* Each = Sub<UDabdabaSafetySubsystem>())
					{
						Each->ModAction(ReportId, Target, Action, Reason);
					}
				});
			}, Action.ToString().Contains(TEXT("_ban")) ? EDabdabaButtonStyle::Danger : EDabdabaButtonStyle::Outline));
		}
		Detail.Add(UI.Wrap(Actions, 6.f));
	}
	else
	{
		Detail.Add(UI.Para(DabdabaText::Get(TEXT("Mod.Pick"))));
	}
	return UI.Row({ FDabdabaItem(UI.Scroll(UI.Column(Queue, 6.f)), 1.f), FDabdabaItem(MainScroll(UI, UI.Column(Detail)), 1.8f) }, 18.f);
}

FVector2D UDabdabaEmoteWheel::SlotOffset(int32 Place, double Radius)
{
	const double Angle = UE_DOUBLE_TWO_PI * Place / PerPage;
	// Wider than tall: names are long and phones are short.
	return FVector2D(FMath::Sin(Angle) * Radius * 1.45, -FMath::Cos(Angle) * Radius);
}

UWidget* UDabdabaEmoteWheel::Build(const FDabdabaUI& UI)
{
	UCanvasPanel* Panel = UI.Panel();
	FDabdabaUI::PlaceFull(Panel, UI.Tappable(UI.Box(nullptr, EDabdabaUIColour::Clear, 0.f), [this]() { Close(); }, EDabdabaButtonStyle::Bare, FMargin(0.f), 0.f), 0);
	auto Emotes = [this]() { const APlayerState* State = GetDabdabaPlayerState(); const APawn* Pawn = GetDabdabaCharacter();
		UDabdabaEmoteComponent* Found = Pawn ? Pawn->FindComponentByClass<UDabdabaEmoteComponent>() : nullptr;
		return Found ? Found : State ? State->FindComponentByClass<UDabdabaEmoteComponent>() : nullptr; };
	const UDabdabaEmoteComponent* Component = Emotes();
	const TArray<FString> Loadout = Component ? Component->GetLoadout() : TArray<FString>();
	const UDabdabaContentSubsystem* Content = Sub<UDabdabaContentSubsystem>();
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
		const FDabdabaEmoteRow* Row = Content ? Content->FindRow<FDabdabaEmoteRow>(TEXT("Emotes"), Id) : nullptr;
		const FText Label = DabdabaText::Has(NameKey) ? DabdabaText::Get(NameKey) : Row ? FText::FromString(Row->DisplayName) : FText::FromName(Id);
		FDabdabaUI::Place(Panel, UI.Button(Label, [this, Emotes, Id]()
		{
			FName Reason;
			UDabdabaEmoteComponent* Each = Emotes();
			if (Each && Each->PlayEmote(Id, Reason))
			{
				Close();
			}
			else
			{
				SetStatus(Reason.IsNone() ? DabdabaText::Reason(TEXT("not_connected")) : DabdabaText::Get(Reason), true);
				Redraw();
			}
		}, EDabdabaButtonStyle::Hud), Middle, Middle, SlotOffset(Place, 120.0), FVector2D(128, 46), 2);
	}
	UWidget* Centre = UI.Column({
		FDabdabaItem(UI.Text(DabdabaText::Format(TEXT("Emote.Page"), Page + 1, Pages), 14.f, EDabdabaUIColour::Paper, true), 0.f, HAlign_Center),
		UI.Row({ UI.Button(DabdabaText::Get(TEXT("Emote.Previous")), [this, Pages]() { Page = (Page + Pages - 1) % Pages; Redraw(); }, EDabdabaButtonStyle::Hud),
			UI.Button(DabdabaText::Get(TEXT("Emote.Next")), [this, Pages]() { Page = (Page + 1) % Pages; Redraw(); }, EDabdabaButtonStyle::Hud) }),
		FDabdabaItem(StatusLine(UI), 0.f, HAlign_Center) }, 4.f);
	FDabdabaUI::Place(Panel, Centre, Middle, Middle, FVector2D::ZeroVector, FVector2D::ZeroVector, 3);

	// Going quietly: an officer needs a suspect who has stopped resisting.
	const UDabdabaArrestComponent* Arrest = UDabdabaArrestComponent::Get(GetDabdabaCharacter());
	TArray<FDabdabaItem> Side = { UI.Button(DabdabaText::Get(Arrest && Arrest->IsHandsUp() ? TEXT("Emote.HandsDown") : TEXT("Emote.HandsUp")), [this]()
	{
		if (UDabdabaArrestComponent* Each = UDabdabaArrestComponent::Get(GetDabdabaCharacter()))
		{
			Each->ServerSetHandsUp(!Each->IsHandsUp());
			Close();
		}
	}, EDabdabaButtonStyle::Hud) };
	for (const FName Key : UDabdabaChatSubsystem::GetQuickPhraseKeys())
	{
		Side.Add(UI.Button(DabdabaText::Get(Key), [this, Key]()
		{
			if (UDabdabaChatSubsystem* Chat = Sub<UDabdabaChatSubsystem>())
			{
				const EDabdabaChatSendResult Result = Chat->Send(EDabdabaChatKind::Zone, DabdabaText::Get(Key).ToString());
				if (Result == EDabdabaChatSendResult::Sent)
				{
					Close();
					return;
				}
				SetStatus(DabdabaText::Get(TEXT("Chat.Error.") + StaticEnum<EDabdabaChatSendResult>()->GetNameStringByValue(static_cast<int64>(Result))), true);
				Redraw();
			}
		}, EDabdabaButtonStyle::Hud));
	}
	FDabdabaUI::Place(Panel, UI.Sized(UI.Scroll(UI.Column(Side, 6.f)), 170.f, 330.f), FVector2D(0, 0.5), FVector2D(0, 0.5), FVector2D(24, 0), FVector2D::ZeroVector, 2);
	return Panel;
}
