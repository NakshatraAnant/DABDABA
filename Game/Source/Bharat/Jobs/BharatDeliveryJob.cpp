// Copyright [Working title]. All rights reserved.

#include "Jobs/BharatDeliveryJob.h"

#include "Character/BharatCharacter.h"
#include "Engine/World.h"
#include "Jobs/BharatJobPoint.h"
#include "Jobs/BharatJobSubsystem.h"
#include "Law/BharatGameplayHelpers.h"
#include "Vehicles/BharatVehiclePawn.h"
#include "World/BharatWeatherSubsystem.h"

#define LOCTEXT_NAMESPACE "BharatDelivery"

bool UBharatDeliveryJob::IsRidingTwoWheeler() const
{
	const ABharatVehiclePawn* Vehicle = BharatGameplay::GetDrivenVehicle(GetWorker());
	return Vehicle && Vehicle->GetVehicleClass() == EBharatVehicleClass::TwoWheeler;
}

void UBharatDeliveryJob::Reset()
{
	Pickup = nullptr;
	Drop = nullptr;
	Trip = FBharatTripMeter();
	bRained = false;
	SetState(FBharatJobTaskState());
}

void UBharatDeliveryJob::FindOrder()
{
	const float MinM = FBharatTuning::Get(this, TEXT("jobs.pickup_min_m"));
	const float MaxM = FBharatTuning::Get(this, TEXT("jobs.pickup_max_m"));
	Pickup = GetJobs()->PickPoint(EBharatJobPointKind::DeliveryPickup, GetTravelLocation(), 0.f, MaxM * 0.4f);
	Drop = Pickup ? GetJobs()->PickPoint(EBharatJobPointKind::DeliveryDrop, Pickup->GetActorLocation(), FMath::Max(MinM, Row().TaskMinDistanceM), MaxM) : nullptr;
	if (!Pickup || !Drop)
	{
		Reset();
		Tell(LOCTEXT("NoOrder", "No orders near here. Try closer to the restaurants."));
		return;
	}
	FBharatJobTaskState State;
	State.Stage = EBharatJobStage::ToPickup;
	State.Target = Pickup->GetActorLocation();
	State.Instruction = FText::Format(LOCTEXT("Collect", "Collect the order at {0}"), Pickup->DisplayName);
	SetState(State);
}

void UBharatDeliveryJob::HandleAction(const FBharatJobActionRequest& Request)
{
	if (Request.Action == EBharatJobAction::AbandonTask)
	{
		Reset();
	}
	else if (Request.Action != EBharatJobAction::RequestTask)
	{
		Super::HandleAction(Request);
	}
	else if (EditState().Stage == EBharatJobStage::Idle)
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

void UBharatDeliveryJob::TickJob(float DeltaSeconds)
{
	const EBharatJobStage Stage = EditState().Stage;
	if (Stage == EBharatJobStage::ToPickup && HasArrived(EditState().Target) && IsStopped())
	{
		Trip.Start(GetTravelLocation(), NowS());
		const double StraightM = FVector::Dist(Pickup->GetActorLocation(), Drop->GetActorLocation()) / 100.0;
		FBharatJobTaskState State;
		State.Stage = EBharatJobStage::ToDropoff;
		State.Target = Drop->GetActorLocation();
		// The shown timer uses the straight line, so it is never more generous than Nakama's rule on the driven distance.
		State.DeadlineUnix = BharatGameplay::NowUnix(this) + FMath::FloorToInt64(bharat::rules::DeliveryTimerSeconds(StraightM, Row().TaskTimerSecondsPerKm));
		State.Instruction = FText::Format(LOCTEXT("Deliver", "Deliver to {0}"), Drop->DisplayName);
		SetState(State);
		return;
	}
	if (Stage != EBharatJobStage::ToDropoff)
	{
		return;
	}
	Trip.Sample(GetTravelLocation(), NowS(), Row().TaskMaxPlausibleSpeedKmh, FBharatTuning::Get(this, TEXT("jobs.crash_speed_drop_kmh")));
	EditState().DistanceM = static_cast<float>(Trip.DistanceM);
	const UBharatWeatherSubsystem* Weather = GetWorld()->GetSubsystem<UBharatWeatherSubsystem>();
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
		}
		Reset();
	}
}

#undef LOCTEXT_NAMESPACE
