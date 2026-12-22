// Copyright DABDABA. All rights reserved.

#include "Jobs/DabdabaDeliveryJob.h"

#include "Character/DabdabaCharacter.h"
#include "Engine/World.h"
#include "Jobs/DabdabaJobPoint.h"
#include "Jobs/DabdabaJobSubsystem.h"
#include "Law/DabdabaGameplayHelpers.h"
#include "Vehicles/DabdabaVehiclePawn.h"
#include "World/DabdabaWeatherSubsystem.h"

#define LOCTEXT_NAMESPACE "DabdabaDelivery"

bool UDabdabaDeliveryJob::IsRidingTwoWheeler() const
{
	const ADabdabaVehiclePawn* Vehicle = DabdabaGameplay::GetDrivenVehicle(GetWorker());
	return Vehicle && Vehicle->GetVehicleClass() == EDabdabaVehicleClass::TwoWheeler;
}

void UDabdabaDeliveryJob::Reset()
{
	Pickup = nullptr;
	Drop = nullptr;
	Trip = FDabdabaTripMeter();
	bRained = false;
	SetState(FDabdabaJobTaskState());
}

void UDabdabaDeliveryJob::FindOrder()
{
	const float MinM = FDabdabaTuning::Get(this, TEXT("jobs.pickup_min_m"));
	const float MaxM = FDabdabaTuning::Get(this, TEXT("jobs.pickup_max_m"));
	Pickup = GetJobs()->PickPoint(EDabdabaJobPointKind::DeliveryPickup, GetTravelLocation(), 0.f, MaxM * 0.4f);
	Drop = Pickup ? GetJobs()->PickPoint(EDabdabaJobPointKind::DeliveryDrop, Pickup->GetActorLocation(), FMath::Max(MinM, Row().TaskMinDistanceM), MaxM) : nullptr;
	if (!Pickup || !Drop)
	{
		Reset();
		Tell(LOCTEXT("NoOrder", "No orders near here. Try closer to the restaurants."));
		return;
	}
	FDabdabaJobTaskState State;
	State.Stage = EDabdabaJobStage::ToPickup;
	State.Target = Pickup->GetActorLocation();
	State.Instruction = FText::Format(LOCTEXT("Collect", "Collect the order at {0}"), Pickup->DisplayName);
	SetState(State);
}

void UDabdabaDeliveryJob::HandleAction(const FDabdabaJobActionRequest& Request)
{
	if (Request.Action == EDabdabaJobAction::AbandonTask)
	{
		Reset();
	}
	else if (Request.Action != EDabdabaJobAction::RequestTask)
	{
		Super::HandleAction(Request);
	}
	else if (EditState().Stage == EDabdabaJobStage::Idle)
	{
		if (!IsRidingTwoWheeler())
		{
			Tell(LOCTEXT("NeedBike", "You need a scooter or motorcycle for deliveries."));
		}
		else if (IsCoolingDown())
		{
			Tell(LOCTEXT("Cooldown", "The next order is being cooked."));
		}
		else
		{
			FindOrder();
		}
	}
}

void UDabdabaDeliveryJob::TickJob(float DeltaSeconds)
{
	const EDabdabaJobStage Stage = EditState().Stage;
	if (Stage == EDabdabaJobStage::ToPickup && HasArrived(EditState().Target) && IsStopped())
	{
		Trip.Start(GetTravelLocation(), NowS());
		const double StraightM = FVector::Dist(Pickup->GetActorLocation(), Drop->GetActorLocation()) / 100.0;
		FDabdabaJobTaskState State;
		State.Stage = EDabdabaJobStage::ToDropoff;
		State.Target = Drop->GetActorLocation();
		// The shown timer uses the straight line, so it is never more generous than Nakama's rule on the driven distance.
		State.DeadlineUnix = DabdabaGameplay::NowUnix(this) + FMath::FloorToInt64(dabdaba::rules::DeliveryTimerSeconds(StraightM, Row().TaskTimerSecondsPerKm));
		State.Instruction = FText::Format(LOCTEXT("Deliver", "Deliver to {0}"), Drop->DisplayName);
		SetState(State);
		return;
	}
	if (Stage != EDabdabaJobStage::ToDropoff)
	{
		return;
	}
	Trip.Sample(GetTravelLocation(), NowS(), Row().TaskMaxPlausibleSpeedKmh, FDabdabaTuning::Get(this, TEXT("jobs.crash_speed_drop_kmh")));
	EditState().DistanceM = static_cast<float>(Trip.DistanceM);
	const UDabdabaWeatherSubsystem* Weather = GetWorld()->GetSubsystem<UDabdabaWeatherSubsystem>();
	bRained |= Weather && Weather->IsRaining();
	if (HasArrived(Drop->GetActorLocation()) && IsStopped())
	{
		if (CheckTrip(Trip))
		{
			const TSharedRef<FJsonObject> Facts = MakeShared<FJsonObject>();
			Facts->SetNumberField(TEXT("distance_m"), FMath::RoundToDouble(Trip.DistanceM));
			Facts->SetNumberField(TEXT("duration_s"), FMath::Max(1.0, Trip.DurationS(NowS())));
			Facts->SetBoolField(TEXT("raining"), bRained);
			Report(Facts);
			PlayAnimation(TEXT("job_delivery_handover"));
		}
		Reset();
	}
}

#undef LOCTEXT_NAMESPACE
