// Copyright DABDABA. All rights reserved.

#include "Jobs/DabdabaCourierJob.h"

#include "Character/DabdabaCharacter.h"
#include "Engine/World.h"
#include "Jobs/DabdabaJobPoint.h"
#include "Jobs/DabdabaJobSubsystem.h"
#include "Law/DabdabaGameplayHelpers.h"
#include "Law/DabdabaLawSubsystem.h"

#define LOCTEXT_NAMESPACE "DabdabaCourier"

void UDabdabaCourierJob::Reset()
{
	Pickup = nullptr;
	Drop = nullptr;
	Trip = FDabdabaTripMeter();
	HighestFir = 0;
	SetState(FDabdabaJobTaskState());
}

void UDabdabaCourierJob::HandleAction(const FDabdabaJobActionRequest& Request)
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
	if (EditState().Stage != EDabdabaJobStage::Idle)
	{
		return;
	}
	if (IsCoolingDown())
	{
		Tell(LOCTEXT("Cooldown", "Lie low for a minute."));
		return;
	}
	const float MinM = FDabdabaTuning::Get(this, TEXT("jobs.pickup_min_m"));
	const float MaxM = FDabdabaTuning::Get(this, TEXT("jobs.pickup_max_m"));
	Pickup = GetJobs()->PickPoint(EDabdabaJobPointKind::CourierPickup, GetTravelLocation(), 0.f, MaxM);
	Drop = Pickup ? GetJobs()->PickPoint(EDabdabaJobPointKind::CourierDrop, Pickup->GetActorLocation(), FMath::Max(MinM, Row().TaskMinDistanceM), MaxM) : nullptr;
	if (!Pickup || !Drop)
	{
		Reset();
		Tell(LOCTEXT("NoPackage", "Nothing to move around here."));
		return;
	}
	FDabdabaJobTaskState State;
	State.Stage = EDabdabaJobStage::ToPickup;
	State.Target = Pickup->GetActorLocation();
	State.Instruction = FText::Format(LOCTEXT("Collect", "Collect a package at {0}. Ask no questions."), Pickup->DisplayName);
	SetState(State);
}

TSharedRef<FJsonObject> UDabdabaCourierJob::BuildFacts(bool bCaught) const
{
	const TSharedRef<FJsonObject> Facts = MakeShared<FJsonObject>();
	Facts->SetNumberField(TEXT("distance_m"), FMath::RoundToDouble(Trip.DistanceM));
	Facts->SetNumberField(TEXT("duration_s"), FMath::Max(1.0, Trip.DurationS(NowS())));
	// Nakama accepts up to the default cap; a server-event level 5 pays like level 4.
	Facts->SetNumberField(TEXT("fir_level"), FMath::Clamp(HighestFir, 0, DabdabaLaw::GetLawRules(this).MaxFirLevelDefault));
	Facts->SetBoolField(TEXT("caught"), bCaught);
	return Facts;
}

void UDabdabaCourierJob::TickJob(float DeltaSeconds)
{
	const EDabdabaJobStage Stage = EditState().Stage;
	if (Stage == EDabdabaJobStage::ToPickup && HasArrived(EditState().Target) && IsStopped())
	{
		Trip.Start(GetTravelLocation(), NowS());
		FDabdabaJobTaskState State;
		State.Stage = EDabdabaJobStage::ToDropoff;
		State.Target = Drop->GetActorLocation();
		State.Instruction = FText::Format(LOCTEXT("Drop", "Take the package to {0}. Avoid the police."), Drop->DisplayName);
		SetState(State);
		return;
	}
	if (Stage != EDabdabaJobStage::ToDropoff)
	{
		return;
	}
	Trip.Sample(GetTravelLocation(), NowS(), Row().TaskMaxPlausibleSpeedKmh, FDabdabaTuning::Get(this, TEXT("jobs.crash_speed_drop_kmh")));
	EditState().DistanceM = static_cast<float>(Trip.DistanceM);
	if (const UDabdabaLawSubsystem* Law = GetWorld()->GetSubsystem<UDabdabaLawSubsystem>())
	{
		HighestFir = FMath::Max(HighestFir, Law->GetFirLevel(GetWorker()));
	}
	if (HasArrived(Drop->GetActorLocation()) && IsStopped())
	{
		if (CheckTrip(Trip))
		{
			Report(BuildFacts(false));
			PlayAnimation(TEXT("job_delivery_handover"));
		}
		Reset();
	}
}

bool UDabdabaCourierJob::HandleCaught(APawn* Officer)
{
	if (!IsCarryingPackage())
	{
		return false;
	}
	ADabdabaCharacter* Worker = GetWorker();
	if (UDabdabaLawSubsystem* Law = GetWorld()->GetSubsystem<UDabdabaLawSubsystem>())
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
