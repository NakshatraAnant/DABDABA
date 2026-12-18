// See BharatHistoryApp.h.

#include "UI/Apps/BharatHistoryApp.h"

#include "Engine/World.h"
#include "History/BharatHistoryMissionDefinition.h"
#include "History/BharatHistorySubsystem.h"
#include "UI/BharatMapSubsystem.h"
#include "UI/BharatHistoryMissionScreen.h"
#include "UI/BharatUIManager.h"

namespace
{
	TArray<double> HistoryStartTimes;
}

void FBharatHistoryStarts::Reset()
{
	HistoryStartTimes.Reset();
}

void FBharatHistoryStarts::Note(double NowSeconds)
{
	HistoryStartTimes.RemoveAll([NowSeconds](double Each) { return NowSeconds - Each > HourSeconds; });
	HistoryStartTimes.Add(NowSeconds);
}

int32 FBharatHistoryStarts::SecondsToWait(const TArray<double>& EarlierStarts, double NowSeconds)
{
	double Wait = 0.0;
	TArray<double> LastHour;
	for (const double Each : EarlierStarts)
	{
		if (NowSeconds - Each < HourSeconds)
		{
			LastHour.Add(Each);
			Wait = FMath::Max(Wait, MinuteSeconds - (NowSeconds - Each));
		}
	}
	LastHour.Sort();
	if (LastHour.Num() >= MaxPerHour)
	{
		// Room opens when the oldest of the last five starts is an hour old.
		Wait = FMath::Max(Wait, HourSeconds - (NowSeconds - LastHour[LastHour.Num() - MaxPerHour]));
	}
	return FMath::CeilToInt32(FMath::Max(0.0, Wait));
}

FText FBharatHistoryStarts::Explain(const FText& Reason, double NowSeconds)
{
	TArray<double> Earlier = HistoryStartTimes;
	if (Earlier.Num() > 0)
	{
		// The newest one is the start that was just refused. The backend did not count it, so it is forgotten here too.
		Earlier.Pop();
		HistoryStartTimes.Pop();
	}
	const int32 Wait = SecondsToWait(Earlier, NowSeconds);
	if (Wait <= 0)
	{
		return Reason;
	}
	return Wait <= 60 ? BharatText::Get(TEXT("History.CooldownMinute")) : BharatText::Format(TEXT("History.CooldownHour"), FMath::DivideAndRoundUp(Wait, 60));
}

void UBharatHistoryApp::OnShown()
{
	UBharatHistorySubsystem* History = UBharatHistorySubsystem::Get(this);
	if (!History)
	{
		return;
	}
	History->OnProgressUpdated.AddUniqueDynamic(this, &UBharatHistoryApp::HandleProgress);
	History->RefreshProgress();
	if (!Argument.IsEmpty())
	{
		// Notification 110 is an invitation from a party leader, and its subject is the session to join.
		const FString SessionId = Argument;
		Argument.Reset();
		Confirm(BharatText::Get(TEXT("History.Invite.Title")), BharatText::Get(TEXT("History.Invite.Body")), BharatText::Get(TEXT("History.Join")), [this, SessionId]()
		{
			if (UBharatHistorySubsystem* Each = UBharatHistorySubsystem::Get(this))
			{
				Each->JoinSession(SessionId);
				SetStatus(BharatText::Get(TEXT("History.Joining")), false);
			}
		});
	}
}

void UBharatHistoryApp::HandleProgress()
{
	Redraw();
}

UWidget* UBharatHistoryApp::BuildApp(const FBharatUI& UI)
{
	UBharatHistorySubsystem* History = UBharatHistorySubsystem::Get(this);
	if (!History)
	{
		return UI.Para(BharatText::Get(TEXT("Common.NoCharacter")));
	}
	const TArray<FName> Done = History->GetCompletedMissions();
	if (UBharatHistoryMissionDefinition* Mission = Open.IsNone() ? nullptr : History->GetMission(Open))
	{
		TArray<FBharatItem> Rows = { UI.Button(BharatText::Get(TEXT("Common.Back")), [this]() { Open = NAME_None; Redraw(); }), UI.Heading(Mission->DisplayName, 28.f), UI.Small(Mission->DateLabel), UI.Para(Mission->Summary, EBharatUIColour::Paper) };
		if (Done.Contains(Mission->MissionId))
		{
			Rows.Add(UBharatHistoryMissionScreen::BuildRecord(UI, *Mission));
		}
		else
		{
			Rows.Add(UI.Small(BharatText::Get(TEXT("History.Where"))));
			for (const FName PlaceId : Mission->PlaceIds)
			{
				FBharatHistoryPlaceRow Place;
				if (History->GetPlace(PlaceId, Place))
				{
					Rows.Add(UI.Text(FText::FromString(Place.DisplayName)));
				}
			}
		}
		return MainScroll(UI, UI.Column(Rows));
	}
	TArray<FBharatItem> Rows = { UI.Para(BharatText::Get(TEXT("History.Help"))) };
	for (UBharatHistoryMissionDefinition* Mission : History->GetAllMissions())
	{
		if (!Mission)
		{
			continue;
		}
		const FName Id = Mission->MissionId;
		const bool bDone = Done.Contains(Id);
		const TCHAR* State = bDone ? TEXT("History.Done") : Mission->bFullyAuthored ? TEXT("History.AtSite") : TEXT("History.ComingLater");
		Rows.Add(UI.Tappable(UI.Row({
			FBharatItem(UI.Icon(bDone ? EBharatShape::Star : EBharatShape::Diamond, bDone ? EBharatUIColour::Gold : EBharatUIColour::Muted, 16.f), 0.f, HAlign_Center, VAlign_Center),
			FBharatItem(UI.Column({ UI.Text(Mission->DisplayName, 16.f, EBharatUIColour::Paper, true), UI.Small(Mission->DateLabel) }, 1.f), 1.f),
			FBharatItem(UI.Small(BharatText::Get(State), bDone ? EBharatUIColour::Teal : EBharatUIColour::Muted, true), 0.f, HAlign_Right, VAlign_Center) }), [this, Id]() { Open = Id; Redraw(); }));
	}
	const TArray<FName> Badges = History->GetBadges();
	if (Badges.Num() > 0)
	{
		Rows.Add(UI.Small(BharatText::Format(TEXT("History.Badges"), Badges.Num()), EBharatUIColour::Gold, true));
	}
	return MainScroll(UI, UI.Column(Rows));
}

UWidget* UBharatHistoryOfferScreen::BuildApp(const FBharatUI& UI)
{
	UBharatHistorySubsystem* History = UBharatHistorySubsystem::Get(this);
	const FName MissionId(*Argument);
	const UBharatHistoryMissionDefinition* Mission = History ? History->GetMission(MissionId) : nullptr;
	if (!Mission)
	{
		return UI.Para(BharatText::Reason(TEXT("mission_not_found")));
	}
	FText Blocked;
	const bool bCan = History->CanStartMission(MissionId, Blocked);
	TArray<FBharatItem> Rows = {
		UI.Heading(Mission->DisplayName, 32.f),
		UI.Text(BharatText::Format(TEXT("History.Facts"), Mission->DateLabel, Mission->MaxPlayers, Mission->DurationMinutesMin, Mission->DurationMinutesMax), 14.f, EBharatUIColour::Muted),
		UI.Para(Mission->Summary, EBharatUIColour::Paper, 16.f) };
	if (Mission->MissionType == EBharatHistoryMissionType::Witness)
	{
		Rows.Add(UI.Para(BharatText::Get(TEXT("History.WitnessNote")), EBharatUIColour::Saffron));
	}
	else if (Mission->MissionType == EBharatHistoryMissionType::NonViolent)
	{
		Rows.Add(UI.Para(BharatText::Get(TEXT("History.NonViolentNote")), EBharatUIColour::Teal));
	}
	if (!bCan)
	{
		Rows.Add(UI.Para(Blocked, EBharatUIColour::Siren));
	}
	Rows.Add(UI.Button(BharatText::Get(TEXT("History.Start")), [this, MissionId]()
	{
		if (UBharatHistorySubsystem* Each = UBharatHistorySubsystem::Get(this))
		{
			FBharatHistoryStarts::Note(FPlatformTime::Seconds());
			Each->StartMission(MissionId);
			Close();
		}
	}, EBharatButtonStyle::Primary, 48.f, bCan));
	return MainScroll(UI, UI.Column(Rows, 12.f));
}
