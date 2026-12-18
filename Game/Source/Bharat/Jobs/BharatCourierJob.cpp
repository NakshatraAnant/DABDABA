// Copyright [Working title]. All rights reserved.

#include "Jobs/BharatCourierJob.h"

#include "Character/BharatCharacter.h"
#include "Engine/World.h"
#include "Jobs/BharatJobPoint.h"
#include "Jobs/BharatJobSubsystem.h"
#include "Law/BharatGameplayHelpers.h"
#include "Law/BharatLawSubsystem.h"

#define LOCTEXT_NAMESPACE "BharatCourier"

void UBharatCourierJob::Reset()
{
	Pickup = nullptr;
	Drop = nullptr;
	Trip = FBharatTripMeter();
	HighestFir = 0;
	SetState(FBharatJobTaskState());
}

void UBharatCourierJob::HandleAction(const FBharatJobActionRequest& Request)
{
	if (Request.Action == EBharatJobAction::AbandonTask)
	{
		Reset();
		return;
	}
	if (Request.Action != EBharatJobAction::RequestTask)
	{
		Super::HandleAction(Request);
		return;
	}
	if (EditState().Stage != EBharatJobStage::Idle)
	{
		return;
	}
	if (IsCoolingDown())
	{
		Tell(LOCTEXT("Cooldown", "Lie low for a minute."));
		return;
	}
	const float MinM = FBharatTuning::Get(this, TEXT("jobs.pickup_min_m"));
	const float MaxM = FBharatTuning::Get(this, TEXT("jobs.pickup_max_m"));
	Pickup = GetJobs()->PickPoint(EBharatJobPointKind::CourierPickup, GetTravelLocation(), 0.f, MaxM);
	Drop = Pickup ? GetJobs()->PickPoint(EBharatJobPointKind::CourierDrop, Pickup->GetActorLocation(), FMath::Max(MinM, Row().TaskMinDistanceM), MaxM) : nullptr;
	if (!Pickup || !Drop)
	{
		Reset();
		Tell(LOCTEXT("NoPackage", "Nothing to move around here."));
		return;
	}
	FBharatJobTaskState State;
	State.Stage = EBharatJobStage::ToPickup;
	State.Target = Pickup->GetActorLocation();
	State.Instruction = FText::Format(LOCTEXT("Collect", "Collect a package at {0}. Ask no questions."), Pickup->DisplayName);
	SetState(State);
}

TSharedRef<FJsonObject> UBharatCourierJob::BuildFacts(bool bCaught) const
{
	const TSharedRef<FJsonObject> Facts = MakeShared<FJsonObject>();
	Facts->SetNumberField(TEXT("distance_m"), FMath::RoundToDouble(Trip.DistanceM));
	Facts->SetNumberField(TEXT("duration_s"), FMath::Max(1.0, Trip.DurationS(NowS())));
	// Nakama accepts up to the default cap; a server-event level 5 pays like level 4.
	Facts->SetNumberField(TEXT("fir_level"), FMath::Clamp(HighestFir, 0, BharatLaw::GetLawRules(this).MaxFirLevelDefault));
	Facts->SetBoolField(TEXT("caught"), bCaught);
	return Facts;
}

void UBharatCourierJob::TickJob(float DeltaSeconds)
{
	const EBharatJobStage Stage = EditState().Stage;
	if (Stage == EBharatJobStage::ToPickup && HasArrived(EditState().Target) && IsStopped())
	{
		Trip.Start(GetTravelLocation(), NowS());
		FBharatJobTaskState State;
		State.Stage = EBharatJobStage::ToDropoff;
		State.Target = Drop->GetActorLocation();
		State.Instruction = FText::Format(LOCTEXT("Drop", "Take the package to {0}. Avoid the police."), Drop->DisplayName);
		SetState(State);
		return;
	}
	if (Stage != EBharatJobStage::ToDropoff)
	{
		return;
	}
	Trip.Sample(GetTravelLocation(), NowS(), Row().TaskMaxPlausibleSpeedKmh, FBharatTuning::Get(this, TEXT("jobs.crash_speed_drop_kmh")));
	EditState().DistanceM = static_cast<float>(Trip.DistanceM);
	if (const UBharatLawSubsystem* Law = GetWorld()->GetSubsystem<UBharatLawSubsystem>())
	{
		HighestFir = FMath::Max(HighestFir, Law->GetFirLevel(GetWorker()));
	}
	if (HasArrived(Drop->GetActorLocation()) && IsStopped())
	{
		if (CheckTrip(Trip))
		{
			Report(BuildFacts(false));
		}
		Reset();
	}
}

bool UBharatCourierJob::HandleCaught(APawn* Officer)
{
	if (!IsCarryingPackage())
	{
		return false;
	}
	ABharatCharacter* Worker = GetWorker();
	if (UBharatLawSubsystem* Law = GetWorld()->GetSubsystem<UBharatLawSubsystem>())
	{
		Law->ReportCrime(Worker, TEXT("courier_caught"), Worker->GetActorLocation(), Officer);
	}
	// A run stopped within the first metres is below Nakama's minimum trip and pays nothing either way.
	if (Trip.DistanceM >= Row().TaskMinDistanceM)
	{
		Report(BuildFacts(true));
	}
	LastReportS = NowS();
	Reset();
	Tell(LOCTEXT("Caught", "The police took the package. There is an FIR against you."));
	return true;
}

#undef LOCTEXT_NAMESPACE
