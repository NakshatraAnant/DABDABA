// Copyright DABDABA. All rights reserved.

#include "Jobs/DabdabaAutoDriverJob.h"

#include "Character/DabdabaCharacter.h"
#include "Jobs/DabdabaJobPoint.h"
#include "Jobs/DabdabaJobSubsystem.h"
#include "Law/DabdabaGameplayHelpers.h"
#include "Vehicles/DabdabaVehiclePawn.h"

#define LOCTEXT_NAMESPACE "DabdabaAutoDriver"

double UDabdabaAutoDriverJob::RollNpcLimitPercent(const FDabdabaJobRow& InRow, FRandomStream& Stream)
{
	const double High = InRow.TaskBargainRangePercent.Num() == 2 ? InRow.TaskBargainRangePercent[1] : 0.0;
	return Stream.FRandRange(0.f, static_cast<float>(FMath::Max(0.0, High)));
}

bool UDabdabaAutoDriverJob::IsDrivingJobVehicle() const
{
	const ADabdabaVehiclePawn* Vehicle = DabdabaGameplay::GetDrivenVehicle(GetWorker());
	return Vehicle && Vehicle->GetVehicleRowId() == FName(*Row().Vehicle);
}

void UDabdabaAutoDriverJob::Reset()
{
	Pickup = nullptr;
	Dropoff = nullptr;
	PlayerPassenger.Reset();
	Trip = FDabdabaTripMeter();
	SetState(FDabdabaJobTaskState());
}

void UDabdabaAutoDriverJob::FindPassenger()
{
	const float MinM = FDabdabaTuning::Get(this, TEXT("jobs.pickup_min_m"));
	const float MaxM = FDabdabaTuning::Get(this, TEXT("jobs.pickup_max_m"));
	Pickup = GetJobs()->PickPoint(EDabdabaJobPointKind::Fare, GetTravelLocation(), 0.f, MaxM * 0.4f);
	Dropoff = Pickup ? GetJobs()->PickPoint(EDabdabaJobPointKind::Fare, Pickup->GetActorLocation(), FMath::Max(MinM, Row().TaskMinDistanceM), MaxM) : nullptr;
	if (!Pickup || !Dropoff || Pickup == Dropoff)
	{
		Reset();
		Tell(LOCTEXT("NoPassenger", "No passengers near here. Drive to a busier street."));
		return;
	}
	Destination = Dropoff->GetActorLocation();
	FDabdabaJobTaskState State;
	State.Stage = EDabdabaJobStage::ToPickup;
	State.Target = Pickup->GetActorLocation();
	State.Instruction = FText::Format(LOCTEXT("Pickup", "Pick up a passenger at {0}"), Pickup->DisplayName);
	SetState(State);
}

bool UDabdabaAutoDriverJob::OfferPlayerFare(ADabdabaCharacter* Passenger, const FVector& InDestination)
{
	const EDabdabaJobStage Stage = EditState().Stage;
	const ADabdabaVehiclePawn* Vehicle = DabdabaGameplay::GetDrivenVehicle(GetWorker());
	if (!Passenger || !IsDrivingJobVehicle() || !Vehicle->GetPassengers().Contains(Passenger) || (Stage != EDabdabaJobStage::Idle && Stage != EDabdabaJobStage::ToPickup))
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
	FDabdabaJobTaskState State;
	State.Stage = EDabdabaJobStage::Offer;
	State.Target = Destination;
	State.Instruction = LOCTEXT("PlayerOffer", "Your passenger is ready. Meter, or name a price?");
	SetState(State);
	return true;
}

void UDabdabaAutoDriverJob::HandleAction(const FDabdabaJobActionRequest& Request)
{
	const EDabdabaJobStage Stage = EditState().Stage;
	switch (Request.Action)
	{
	case EDabdabaJobAction::RequestTask:
		if (Stage != EDabdabaJobStage::Idle)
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
	case EDabdabaJobAction::AcceptMeter:
		if (Stage == EDabdabaJobStage::Offer)
		{
			Accept(false, 0.0);
		}
		break;
	case EDabdabaJobAction::AcceptBargain:
		if (Stage == EDabdabaJobStage::Offer)
		{
			const TArray<int32>& Range = Row().TaskBargainRangePercent;
			if (Range.Num() != 2 || !dabdaba::rules::IsBargainPercentValid(Request.Value, Range[0], Range[1]))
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
	case EDabdabaJobAction::AbandonTask:
		Reset();
		break;
	default:
		Super::HandleAction(Request);
		break;
	}
}

void UDabdabaAutoDriverJob::Accept(bool bBargain, double Percent)
{
	bBargained = bBargain;
	AgreedPercent = Percent;
	PlayAnimation(bBargain ? FName(TEXT("soc_bargain")) : FName(TEXT("job_auto_meter_flag")));
	Trip.Start(GetTravelLocation(), NowS());
	FDabdabaJobTaskState State;
	State.Stage = EDabdabaJobStage::ToDropoff;
	State.Target = Destination;
	State.Instruction = Dropoff ? FText::Format(LOCTEXT("Drop", "Drive to {0}"), Dropoff->DisplayName) : LOCTEXT("DropPlayer", "Drive to the marker");
	SetState(State);
}

void UDabdabaAutoDriverJob::TickJob(float DeltaSeconds)
{
	const EDabdabaJobStage Stage = EditState().Stage;
	if (Stage == EDabdabaJobStage::Idle)
	{
		return;
	}
	if (Stage == EDabdabaJobStage::ToPickup)
	{
		if (IsDrivingJobVehicle() && HasArrived(EditState().Target) && IsStopped())
		{
			FRandomStream Stream(FMath::Rand());
			NpcLimitPercent = RollNpcLimitPercent(Row(), Stream);
			OfferS = NowS();
			EditState().Stage = EDabdabaJobStage::Offer;
			EditState().Target = Destination;
			EditState().Instruction = FText::Format(LOCTEXT("Offer", "\"{0}?\" Use the meter, or name a price."), Dropoff->DisplayName);
		}
		return;
	}
	if (Stage == EDabdabaJobStage::Offer)
	{
		if (NowS() - OfferS > FDabdabaTuning::Get(this, TEXT("jobs.fare_offer_timeout_s")))
		{
			Reset();
			Tell(LOCTEXT("OfferExpired", "The passenger took another auto."));
		}
		return;
	}

	Trip.Sample(GetTravelLocation(), NowS(), Row().TaskMaxPlausibleSpeedKmh, FDabdabaTuning::Get(this, TEXT("jobs.crash_speed_drop_kmh")));
	EditState().DistanceM = static_cast<float>(Trip.DistanceM);
	if (!IsDrivingJobVehicle())
	{
		Reset();
		Tell(LOCTEXT("LeftAuto", "You left the auto. The fare is lost."));
		return;
	}
	if (Dropoff == nullptr)
	{
		const ADabdabaVehiclePawn* Vehicle = DabdabaGameplay::GetDrivenVehicle(GetWorker());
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

void UDabdabaAutoDriverJob::Complete()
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
		Facts->SetBoolField(TEXT("fast"), StraightKmh >= FDabdabaTuning::Get(this, TEXT("jobs.fast_trip_kmh")));
		Facts->SetBoolField(TEXT("crashed"), Trip.bCrashed);
		Report(Facts);
	}
	Reset();
}

#undef LOCTEXT_NAMESPACE
