// Copyright [Working title]. All rights reserved.

#include "Jobs/BharatAutoDriverJob.h"

#include "Character/BharatCharacter.h"
#include "Jobs/BharatJobPoint.h"
#include "Jobs/BharatJobSubsystem.h"
#include "Law/BharatGameplayHelpers.h"
#include "Vehicles/BharatVehiclePawn.h"

#define LOCTEXT_NAMESPACE "BharatAutoDriver"

double UBharatAutoDriverJob::RollNpcLimitPercent(const FBharatJobRow& InRow, FRandomStream& Stream)
{
	const double High = InRow.TaskBargainRangePercent.Num() == 2 ? InRow.TaskBargainRangePercent[1] : 0.0;
	return Stream.FRandRange(0.f, static_cast<float>(FMath::Max(0.0, High)));
}

bool UBharatAutoDriverJob::IsDrivingJobVehicle() const
{
	const ABharatVehiclePawn* Vehicle = BharatGameplay::GetDrivenVehicle(GetWorker());
	return Vehicle && Vehicle->GetVehicleRowId() == FName(*Row().Vehicle);
}

void UBharatAutoDriverJob::Reset()
{
	Pickup = nullptr;
	Dropoff = nullptr;
	PlayerPassenger.Reset();
	Trip = FBharatTripMeter();
	SetState(FBharatJobTaskState());
}

void UBharatAutoDriverJob::FindPassenger()
{
	const float MinM = FBharatTuning::Get(this, TEXT("jobs.pickup_min_m"));
	const float MaxM = FBharatTuning::Get(this, TEXT("jobs.pickup_max_m"));
	Pickup = GetJobs()->PickPoint(EBharatJobPointKind::Fare, GetTravelLocation(), 0.f, MaxM * 0.4f);
	Dropoff = Pickup ? GetJobs()->PickPoint(EBharatJobPointKind::Fare, Pickup->GetActorLocation(), FMath::Max(MinM, Row().TaskMinDistanceM), MaxM) : nullptr;
	if (!Pickup || !Dropoff || Pickup == Dropoff)
	{
		Reset();
		Tell(LOCTEXT("NoPassenger", "No passengers near here. Drive to a busier street."));
		return;
	}
	Destination = Dropoff->GetActorLocation();
	FBharatJobTaskState State;
	State.Stage = EBharatJobStage::ToPickup;
	State.Target = Pickup->GetActorLocation();
	State.Instruction = FText::Format(LOCTEXT("Pickup", "Pick up a passenger at {0}"), Pickup->DisplayName);
	SetState(State);
}

bool UBharatAutoDriverJob::OfferPlayerFare(ABharatCharacter* Passenger, const FVector& InDestination)
{
	const EBharatJobStage Stage = EditState().Stage;
	const ABharatVehiclePawn* Vehicle = BharatGameplay::GetDrivenVehicle(GetWorker());
	if (!Passenger || !IsDrivingJobVehicle() || !Vehicle->GetPassengers().Contains(Passenger) || (Stage != EBharatJobStage::Idle && Stage != EBharatJobStage::ToPickup))
	{
		return false;
	}
	if (FVector::Dist(InDestination, GetTravelLocation()) < Row().TaskMinDistanceM * 100.0)
	{
		return false; // too short to be a fare: Nakama would refuse it
	}
	Reset();
	PlayerPassenger = Passenger;
	Destination = InDestination;
	// The passenger agreed by asking; a player negotiates by voice, so any percent in the legal range stands.
	NpcLimitPercent = Row().TaskBargainRangePercent.Num() == 2 ? Row().TaskBargainRangePercent[1] : 0.0;
	OfferS = NowS();
	FBharatJobTaskState State;
	State.Stage = EBharatJobStage::Offer;
	State.Target = Destination;
	State.Instruction = LOCTEXT("PlayerOffer", "Your passenger is ready. Meter, or name a price?");
	SetState(State);
	return true;
}

void UBharatAutoDriverJob::HandleAction(const FBharatJobActionRequest& Request)
{
	const EBharatJobStage Stage = EditState().Stage;
	switch (Request.Action)
	{
	case EBharatJobAction::RequestTask:
		if (Stage != EBharatJobStage::Idle)
		{
			return;
		}
		if (!IsDrivingJobVehicle())
		{
			Tell(LOCTEXT("NeedAuto", "Get behind the handlebar of an auto first."));
		}
		else if (IsCoolingDown())
		{
			Tell(LOCTEXT("Cooldown", "Take a breath. The next passenger is coming."));
		}
		else
		{
			FindPassenger();
		}
		break;
	case EBharatJobAction::AcceptMeter:
		if (Stage == EBharatJobStage::Offer)
		{
			Accept(false, 0.0);
		}
		break;
	case EBharatJobAction::AcceptBargain:
		if (Stage == EBharatJobStage::Offer)
		{
			const TArray<int32>& Range = Row().TaskBargainRangePercent;
			if (Range.Num() != 2 || !bharat::rules::IsBargainPercentValid(Request.Value, Range[0], Range[1]))
			{
				Tell(LOCTEXT("BadBargain", "That price is not even funny. Stay closer to the meter."));
			}
			else if (Request.Value > NpcLimitPercent)
			{
				// One greedy offer sends an NPC to the next auto; that is the risk of not using the meter.
				Reset();
				LastReportS = NowS();
				Tell(LOCTEXT("WalkedAway", "\"Too much, bhaiya.\" The passenger walked away."));
			}
			else
			{
				Accept(true, Request.Value);
			}
		}
		break;
	case EBharatJobAction::AbandonTask:
		Reset();
		break;
	default:
		Super::HandleAction(Request);
		break;
	}
}

void UBharatAutoDriverJob::Accept(bool bBargain, double Percent)
{
	bBargained = bBargain;
	AgreedPercent = Percent;
	Trip.Start(GetTravelLocation(), NowS());
	FBharatJobTaskState State;
	State.Stage = EBharatJobStage::ToDropoff;
	State.Target = Destination;
	State.Instruction = Dropoff ? FText::Format(LOCTEXT("Drop", "Drive to {0}"), Dropoff->DisplayName) : LOCTEXT("DropPlayer", "Drive to the marker");
	SetState(State);
}

void UBharatAutoDriverJob::TickJob(float DeltaSeconds)
{
	const EBharatJobStage Stage = EditState().Stage;
	if (Stage == EBharatJobStage::Idle)
	{
		return;
	}
	if (Stage == EBharatJobStage::ToPickup)
	{
		if (IsDrivingJobVehicle() && HasArrived(EditState().Target) && IsStopped())
		{
			FRandomStream Stream(FMath::Rand());
			NpcLimitPercent = RollNpcLimitPercent(Row(), Stream);
			OfferS = NowS();
			EditState().Stage = EBharatJobStage::Offer;
			EditState().Target = Destination;
			EditState().Instruction = FText::Format(LOCTEXT("Offer", "\"{0}?\" Use the meter, or name a price."), Dropoff->DisplayName);
		}
		return;
	}
	if (Stage == EBharatJobStage::Offer)
	{
		if (NowS() - OfferS > FBharatTuning::Get(this, TEXT("jobs.fare_offer_timeout_s")))
		{
			Reset();
			Tell(LOCTEXT("OfferExpired", "The passenger took another auto."));
		}
		return;
	}

	Trip.Sample(GetTravelLocation(), NowS(), Row().TaskMaxPlausibleSpeedKmh, FBharatTuning::Get(this, TEXT("jobs.crash_speed_drop_kmh")));
	EditState().DistanceM = static_cast<float>(Trip.DistanceM);
	if (!IsDrivingJobVehicle())
	{
		Reset();
		Tell(LOCTEXT("LeftAuto", "You left the auto. The fare is lost."));
		return;
	}
	if (Dropoff == nullptr)
	{
		const ABharatVehiclePawn* Vehicle = BharatGameplay::GetDrivenVehicle(GetWorker());
		if (!PlayerPassenger.IsValid() || !Vehicle->GetPassengers().Contains(PlayerPassenger.Get()))
		{
			Reset();
			Tell(LOCTEXT("PassengerLeft", "Your passenger got out before the destination."));
			return;
		}
	}
	if (HasArrived(Destination) && IsStopped())
	{
		Complete();
	}
}

void UBharatAutoDriverJob::Complete()
{
	if (CheckTrip(Trip))
	{
		const double Duration = FMath::Max(1.0, Trip.DurationS(NowS()));
		const double StraightKmh = Trip.StraightLineM(GetTravelLocation()) / Duration * 3.6;
		const TSharedRef<FJsonObject> Facts = MakeShared<FJsonObject>();
		Facts->SetNumberField(TEXT("distance_m"), FMath::RoundToDouble(Trip.DistanceM));
		Facts->SetNumberField(TEXT("duration_s"), Duration);
		Facts->SetStringField(TEXT("fare_mode"), bBargained ? TEXT("bargain") : TEXT("meter"));
		if (bBargained)
		{
			Facts->SetNumberField(TEXT("bargain_percent"), AgreedPercent);
		}
		// "Fast" looks at the straight line, so circling the block to run the meter never earns the tip.
		Facts->SetBoolField(TEXT("fast"), StraightKmh >= FBharatTuning::Get(this, TEXT("jobs.fast_trip_kmh")));
		Facts->SetBoolField(TEXT("crashed"), Trip.bCrashed);
		Report(Facts);
	}
	Reset();
}

#undef LOCTEXT_NAMESPACE
