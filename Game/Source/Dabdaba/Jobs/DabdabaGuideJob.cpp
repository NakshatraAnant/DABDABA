// Copyright DABDABA. All rights reserved.

#include "Jobs/DabdabaGuideJob.h"

#include "Character/DabdabaCharacter.h"
#include "Core/DabdabaTypes.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "EngineUtils.h"
#include "History/DabdabaHeritageSite.h"
#include "History/DabdabaHistorySubsystem.h"
#include "History/DabdabaHistoryTypes.h"
#include "Law/DabdabaGameplayHelpers.h"

#define LOCTEXT_NAMESPACE "DabdabaGuide"

void UDabdabaGuideJob::Reset()
{
	Site = nullptr;
	Stops.Reset();
	Summary.Reset();
	HeardSeconds.Reset();
	StopIndex = 0;
	CityVisitors = 0;
	StopSeconds = 0.f;
	TalkSeconds = 0.f;
	SetState(FDabdabaJobTaskState());
}

ADabdabaHeritageSite* UDabdabaGuideJob::FindSite(FText& OutReason) const
{
	const ADabdabaCharacter* Worker = GetWorker();
	const FDabdabaPlayerProfile* Profile = DabdabaGameplay::GetProfile(Worker);
	OutReason = LOCTEXT("GoToSite", "Stand at a heritage site to start a tour.");
	for (TActorIterator<ADabdabaHeritageSite> It(GetWorld()); Worker && It; ++It)
	{
		if (!It->ContainsLocation(Worker->GetActorLocation()))
		{
			continue;
		}
		if (Profile && Profile->GuidePlaces.Contains(It->PlaceId))
		{
			return *It;
		}
		OutReason = LOCTEXT("NotLicensed", "Finish this site's flashback and pass its quiz to guide here.");
	}
	return nullptr;
}

void UDabdabaGuideJob::HandleAction(const FDabdabaJobActionRequest& Request)
{
	if (Request.Action == EDabdabaJobAction::AbandonTask)
	{
		Reset();
		return;
	}
	if (Request.Action != EDabdabaJobAction::RequestTask)
	{
		Super::HandleAction(Request);
		return;
	}
	if (EditState().Stage == EDabdabaJobStage::Idle)
	{
		StartTour();
	}
}

void UDabdabaGuideJob::StartTour()
{
	if (IsCoolingDown())
	{
		Tell(LOCTEXT("Cooldown", "Rest your voice for a minute."));
		return;
	}
	FText Reason;
	ADabdabaHeritageSite* Found = FindSite(Reason);
	if (!Found)
	{
		Tell(Reason);
		return;
	}
	Reset();
	Site = Found;
	Stops = Found->GetTourStops();
	Stops.SetNum(FMath::Min(Stops.Num(), FMath::Max(1, Row().TaskMaxStops)));
	FDabdabaHistoryPlaceRow Place;
	const UDabdabaHistorySubsystem* History = UDabdabaHistorySubsystem::Get(this);
	Summary = History && History->GetPlace(Found->PlaceId, Place) ? Place.Summary : FString();
	// The city's own visitors, like a vendor's walk-up customers. Half the group stays free for real players.
	CityVisitors = FMath::RandRange(1, FMath::Max(1, Row().TaskMaxVisitors / 2));
	TourStartS = NowS();
	Tell(FText::Format(LOCTEXT("Started", "Visitors on your tour: {0}. Other players can walk with you."), CityVisitors));
	ShowStop();
}

void UDabdabaGuideJob::ShowStop()
{
	FDabdabaJobTaskState State;
	State.Stage = EDabdabaJobStage::Touring;
	State.Target = Stops[StopIndex];
	State.QueueLength = CityVisitors;
	State.Instruction = FText::Format(LOCTEXT("Stop", "Stop {0} of {1}. Walk there and tell your group: {2}"), StopIndex + 1, Stops.Num(),
		FText::FromString(PartForStop(Summary, StopIndex, Stops.Num())));
	SetState(State);
	StopSeconds = 0.f;
}

void UDabdabaGuideJob::TickJob(float DeltaSeconds)
{
	if (EditState().Stage != EDabdabaJobStage::Touring)
	{
		return;
	}
	const ADabdabaCharacter* Worker = GetWorker();
	if (!Site.IsValid() || !Worker || FVector::Dist2D(Worker->GetActorLocation(), Site->GetActorLocation()) > Site->TriggerRadius * 2.f)
	{
		Reset();
		Tell(LOCTEXT("LeftSite", "You left the site, so the tour is over."));
		return;
	}
	const double StopRadius = FDabdabaTuning::Get(this, TEXT("jobs.guide_stop_radius_m")) * 100.0;
	if (Worker->GetCurrentVehicle() || FVector::Dist2D(Worker->GetActorLocation(), Stops[StopIndex]) > StopRadius)
	{
		return;
	}
	StopSeconds += DeltaSeconds;
	TalkSeconds += DeltaSeconds;
	const double GroupRadius = FDabdabaTuning::Get(this, TEXT("jobs.guide_group_radius_m")) * 100.0;
	for (TActorIterator<ADabdabaCharacter> It(GetWorld()); It; ++It)
	{
		const FString Id = *It != Worker && !It->IsDowned() ? DabdabaGameplay::GetCharacterId(*It) : FString();
		if (!Id.IsEmpty() && FVector::Dist(It->GetActorLocation(), Worker->GetActorLocation()) <= GroupRadius)
		{
			HeardSeconds.FindOrAdd(Id) += DeltaSeconds;
		}
	}
	// One second more than Nakama's minimum, so rounding never fails an honest tour.
	if (StopSeconds < Row().TaskMinStopSeconds + 1.f)
	{
		return;
	}
	if (++StopIndex < Stops.Num())
	{
		ShowStop();
		return;
	}
	FinishTour();
}

void UDabdabaGuideJob::FinishTour()
{
	const int32 MaxVisitors = FMath::Max(1, Row().TaskMaxVisitors);
	const TArray<FString> Players = PickAttendees(HeardSeconds, TalkSeconds, FDabdabaTuning::Get(this, TEXT("jobs.guide_attendance_min")), MaxVisitors);
	TArray<TSharedPtr<FJsonValue>> PlayerIds;
	for (const FString& Id : Players)
	{
		PlayerIds.Add(MakeShared<FJsonValueString>(Id));
	}
	const TSharedRef<FJsonObject> Facts = MakeShared<FJsonObject>();
	Facts->SetStringField(TEXT("place_id"), Site->PlaceId.ToString());
	Facts->SetNumberField(TEXT("stops"), Stops.Num());
	Facts->SetNumberField(TEXT("duration_s"), FMath::Max(1.0, NowS() - TourStartS));
	Facts->SetNumberField(TEXT("npc_visitors"), FMath::Min(CityVisitors, MaxVisitors - Players.Num()));
	Facts->SetArrayField(TEXT("visitor_character_ids"), PlayerIds);
	Report(Facts);
	PlayAnimation(TEXT("job_guide_gather"));
	Reset();
	Tell(FText::Format(LOCTEXT("Finished", "The tour is over. Players who stayed with you: {0}."), Players.Num()));
}

TArray<FString> UDabdabaGuideJob::PickAttendees(const TMap<FString, float>& Seconds, float TotalSeconds, float MinShare, int32 MaxCount)
{
	TArray<TPair<FString, float>> Heard;
	for (const TPair<FString, float>& Each : Seconds)
	{
		if (TotalSeconds > 0.f && Each.Value >= TotalSeconds * MinShare)
		{
			Heard.Add(Each);
		}
	}
	Heard.Sort([](const TPair<FString, float>& A, const TPair<FString, float>& B) { return A.Value > B.Value; });
	TArray<FString> Ids;
	for (int32 Index = 0; Index < FMath::Min(Heard.Num(), MaxCount); ++Index)
	{
		Ids.Add(Heard[Index].Key);
	}
	return Ids;
}

FString UDabdabaGuideJob::PartForStop(const FString& Summary, int32 Stop, int32 StopCount)
{
	TArray<FString> Sentences;
	Summary.ParseIntoArray(Sentences, TEXT(". "), true);
	if (Sentences.Num() == 0 || StopCount <= 0)
	{
		return FString();
	}
	const int32 First = FMath::Min(Stop * Sentences.Num() / StopCount, Sentences.Num() - 1);
	const int32 Last = FMath::Clamp((Stop + 1) * Sentences.Num() / StopCount, First + 1, Sentences.Num());
	FString Out;
	for (int32 Index = First; Index < Last; ++Index)
	{
		Out += (Out.IsEmpty() ? TEXT("") : TEXT(" ")) + Sentences[Index].TrimStartAndEnd();
		if (!Out.EndsWith(TEXT(".")))
		{
			Out += TEXT(".");
		}
	}
	return Out;
}

#undef LOCTEXT_NAMESPACE
