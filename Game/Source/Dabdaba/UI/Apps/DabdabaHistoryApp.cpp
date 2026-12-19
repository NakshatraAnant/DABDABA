// See DabdabaHistoryApp.h.

#include "UI/Apps/DabdabaHistoryApp.h"

#include "Engine/World.h"
#include "History/DabdabaHistoryMissionDefinition.h"
#include "History/DabdabaHistorySubsystem.h"
#include "UI/DabdabaMapSubsystem.h"
#include "UI/DabdabaHistoryMissionScreen.h"
#include "UI/DabdabaUIManager.h"

namespace
{
	TArray<double> HistoryStartTimes;
}

void FDabdabaHistoryStarts::Reset()
{
	HistoryStartTimes.Reset();
}

void FDabdabaHistoryStarts::Note(double NowSeconds)
{
	HistoryStartTimes.RemoveAll([NowSeconds](double Each) { return NowSeconds - Each > HourSeconds; });
	HistoryStartTimes.Add(NowSeconds);
}

int32 FDabdabaHistoryStarts::SecondsToWait(const TArray<double>& EarlierStarts, double NowSeconds)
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

FText FDabdabaHistoryStarts::Explain(const FText& Reason, double NowSeconds)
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
	return Wait <= 60 ? DabdabaText::Get(TEXT("History.CooldownMinute")) : DabdabaText::Format(TEXT("History.CooldownHour"), FMath::DivideAndRoundUp(Wait, 60));
}

void UDabdabaHistoryApp::OnShown()
{
	UDabdabaHistorySubsystem* History = UDabdabaHistorySubsystem::Get(this);
	if (!History)
	{
		return;
	}
	History->OnProgressUpdated.AddUniqueDynamic(this, &UDabdabaHistoryApp::HandleProgress);
	History->RefreshProgress();
	if (!Argument.IsEmpty())
	{
		// Notification 110 is an invitation from a party leader, and its subject is the session to join.
		const FString SessionId = Argument;
		Argument.Reset();
		Confirm(DabdabaText::Get(TEXT("History.Invite.Title")), DabdabaText::Get(TEXT("History.Invite.Body")), DabdabaText::Get(TEXT("History.Join")), [this, SessionId]()
		{
			if (UDabdabaHistorySubsystem* Each = UDabdabaHistorySubsystem::Get(this))
			{
				Each->JoinSession(SessionId);
				SetStatus(DabdabaText::Get(TEXT("History.Joining")), false);
			}
		});
	}
}

void UDabdabaHistoryApp::HandleProgress()
{
	Redraw();
}

UWidget* UDabdabaHistoryApp::BuildApp(const FDabdabaUI& UI)
{
	UDabdabaHistorySubsystem* History = UDabdabaHistorySubsystem::Get(this);
	if (!History)
	{
		return UI.Para(DabdabaText::Get(TEXT("Common.NoCharacter")));
	}
	const TArray<FName> Done = History->GetCompletedMissions();
	if (UDabdabaHistoryMissionDefinition* Mission = Open.IsNone() ? nullptr : History->GetMission(Open))
	{
		TArray<FDabdabaItem> Rows = { UI.Button(DabdabaText::Get(TEXT("Common.Back")), [this]() { Open = NAME_None; Redraw(); }), UI.Heading(Mission->DisplayName, 28.f), UI.Small(Mission->DateLabel), UI.Para(Mission->Summary, EDabdabaUIColour::Paper) };
		if (Done.Contains(Mission->MissionId))
		{
			Rows.Add(UDabdabaHistoryMissionScreen::BuildRecord(UI, *Mission));
		}
		else
		{
			Rows.Add(UI.Small(DabdabaText::Get(TEXT("History.Where"))));
			for (const FName PlaceId : Mission->PlaceIds)
			{
				FDabdabaHistoryPlaceRow Place;
				if (History->GetPlace(PlaceId, Place))
				{
					Rows.Add(UI.Text(FText::FromString(Place.DisplayName)));
				}
			}
		}
		return MainScroll(UI, UI.Column(Rows));
	}
	TArray<FDabdabaItem> Rows = { UI.Para(DabdabaText::Get(TEXT("History.Help"))) };
	for (UDabdabaHistoryMissionDefinition* Mission : History->GetAllMissions())
	{
		if (!Mission)
		{
			continue;
		}
		const FName Id = Mission->MissionId;
		const bool bDone = Done.Contains(Id);
		const TCHAR* State = bDone ? TEXT("History.Done") : Mission->bFullyAuthored ? TEXT("History.AtSite") : TEXT("History.ComingLater");
		Rows.Add(UI.Tappable(UI.Row({
			FDabdabaItem(UI.Icon(bDone ? EDabdabaShape::Star : EDabdabaShape::Diamond, bDone ? EDabdabaUIColour::Gold : EDabdabaUIColour::Muted, 16.f), 0.f, HAlign_Center, VAlign_Center),
			FDabdabaItem(UI.Column({ UI.Text(Mission->DisplayName, 16.f, EDabdabaUIColour::Paper, true), UI.Small(Mission->DateLabel) }, 1.f), 1.f),
			FDabdabaItem(UI.Small(DabdabaText::Get(State), bDone ? EDabdabaUIColour::Teal : EDabdabaUIColour::Muted, true), 0.f, HAlign_Right, VAlign_Center) }), [this, Id]() { Open = Id; Redraw(); }));
	}
	const TArray<FName> Badges = History->GetBadges();
	if (Badges.Num() > 0)
	{
		Rows.Add(UI.Small(DabdabaText::Format(TEXT("History.Badges"), Badges.Num()), EDabdabaUIColour::Gold, true));
	}
	return MainScroll(UI, UI.Column(Rows));
}

UWidget* UDabdabaHistoryOfferScreen::BuildApp(const FDabdabaUI& UI)
{
	UDabdabaHistorySubsystem* History = UDabdabaHistorySubsystem::Get(this);
	const FName MissionId(*Argument);
	const UDabdabaHistoryMissionDefinition* Mission = History ? History->GetMission(MissionId) : nullptr;
	if (!Mission)
	{
		return UI.Para(DabdabaText::Reason(TEXT("mission_not_found")));
	}
	FText Blocked;
	const bool bCan = History->CanStartMission(MissionId, Blocked);
	TArray<FDabdabaItem> Rows = {
		UI.Heading(Mission->DisplayName, 32.f),
		UI.Text(DabdabaText::Format(TEXT("History.Facts"), Mission->DateLabel, Mission->MaxPlayers, Mission->DurationMinutesMin, Mission->DurationMinutesMax), 14.f, EDabdabaUIColour::Muted),
		UI.Para(Mission->Summary, EDabdabaUIColour::Paper, 16.f) };
	if (Mission->MissionType == EDabdabaHistoryMissionType::Witness)
	{
		Rows.Add(UI.Para(DabdabaText::Get(TEXT("History.WitnessNote")), EDabdabaUIColour::Saffron));
	}
	else if (Mission->MissionType == EDabdabaHistoryMissionType::NonViolent)
	{
		Rows.Add(UI.Para(DabdabaText::Get(TEXT("History.NonViolentNote")), EDabdabaUIColour::Teal));
	}
	if (!bCan)
	{
		Rows.Add(UI.Para(Blocked, EDabdabaUIColour::Siren));
	}
	Rows.Add(UI.Button(DabdabaText::Get(TEXT("History.Start")), [this, MissionId]()
	{
		if (UDabdabaHistorySubsystem* Each = UDabdabaHistorySubsystem::Get(this))
		{
			FDabdabaHistoryStarts::Note(FPlatformTime::Seconds());
			Each->StartMission(MissionId);
			Close();
		}
	}, EDabdabaButtonStyle::Primary, 48.f, bCan));
	return MainScroll(UI, UI.Column(Rows, 12.f));
}
