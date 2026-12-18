// Copyright [Working title]. All rights reserved.

#include "Jobs/BharatJobBase.h"

#include "Character/BharatCharacter.h"
#include "Engine/World.h"
#include "Jobs/BharatJobComponent.h"
#include "Jobs/BharatJobSubsystem.h"
#include "Law/BharatGameplayHelpers.h"

#define LOCTEXT_NAMESPACE "BharatJobs"

void FBharatTripMeter::Start(const FVector& Location, double NowS)
{
	*this = FBharatTripMeter();
	StartLocation = Location;
	LastLocation = Location;
	StartS = NowS;
	LastS = NowS;
	bRunning = true;
}

void FBharatTripMeter::Sample(const FVector& Location, double NowS, double SpeedLimitKmh, double CrashDropKmh)
{
	const double DeltaS = NowS - LastS;
	if (!bRunning || DeltaS <= 0.0)
	{
		return;
	}
	const double StepM = FVector::Dist(Location, LastLocation) / 100.0;
	const double SpeedKmh = StepM / DeltaS * 3.6;
	LastLocation = Location;
	LastS = NowS;
	if (SpeedLimitKmh > 0.0 && SpeedKmh > SpeedLimitKmh * 2.0)
	{
		return; // a teleport (respawn, unstuck), not driving
	}
	DistanceM += StepM;
	MaxSpeedKmh = FMath::Max(MaxSpeedKmh, SpeedKmh);
	// Brakes cannot take this much speed off this quickly; only hitting something does.
	if (LastSpeedKmh - SpeedKmh > CrashDropKmh * (1.0 + DeltaS))
	{
		bCrashed = true;
	}
	LastSpeedKmh = SpeedKmh;
}

UWorld* UBharatJobBase::GetWorld() const
{
	const UBharatJobComponent* Component = HasAnyFlags(RF_ClassDefaultObject) ? nullptr : GetComponent();
	return Component ? Component->GetWorld() : nullptr;
}

UBharatJobComponent* UBharatJobBase::GetComponent() const
{
	return Cast<UBharatJobComponent>(GetOuter());
}

ABharatCharacter* UBharatJobBase::GetWorker() const
{
	const UBharatJobComponent* Component = GetComponent();
	return Component ? Cast<ABharatCharacter>(Component->GetOwner()) : nullptr;
}

UBharatJobSubsystem* UBharatJobBase::GetJobs() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetSubsystem<UBharatJobSubsystem>() : nullptr;
}

void UBharatJobBase::BeginShift()
{
	if (const FBharatJobRow* Found = BharatJobs::FindJob(this, GetComponent()->GetActiveJob()))
	{
		CachedRow = *Found;
	}
	ShiftStartS = NowS();
	SetState(FBharatJobTaskState());
}

void UBharatJobBase::EndShift()
{
	SetState(FBharatJobTaskState());
}

void UBharatJobBase::TickJob(float DeltaSeconds)
{
}

void UBharatJobBase::HandleAction(const FBharatJobActionRequest& Request)
{
	Tell(LOCTEXT("WrongAction", "That is not part of this job."));
}

const FBharatJobRow& UBharatJobBase::Row() const
{
	return CachedRow;
}

void UBharatJobBase::SetState(const FBharatJobTaskState& State)
{
	GetComponent()->TaskState = State;
}

FBharatJobTaskState& UBharatJobBase::EditState()
{
	return GetComponent()->TaskState;
}

void UBharatJobBase::Tell(const FText& Message) const
{
	BharatGameplay::Notify(GetWorker(), TEXT("Jobs"), FText::FromString(CachedRow.DisplayName), Message);
}

double UBharatJobBase::NowS() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetTimeSeconds() : 0.0;
}

bool UBharatJobBase::IsCoolingDown() const
{
	return !bharat::rules::IsCooldownElapsed(LastReportS, NowS(), CachedRow.TaskCooldownS);
}

void UBharatJobBase::Report(const TSharedRef<FJsonObject>& Facts)
{
	LastReportS = NowS();
	if (UBharatJobSubsystem* Jobs = GetJobs())
	{
		Jobs->ReportTask(GetWorker(), GetComponent()->GetActiveJob(), Facts, FBharatTaskReported::CreateUObject(this, &UBharatJobBase::OnReported));
	}
}

void UBharatJobBase::OnReported(const FBharatJobPayment& Payment)
{
	if (Payment.bOk)
	{
		return;
	}
	// Nakama knows things this server does not (a permit, a licence suspended a minute ago). Its "no" ends the shift.
	if (Payment.Reason.Contains(TEXT("job_locked")))
	{
		Tell(LOCTEXT("Locked", "You no longer meet the requirements for this job. Shift ended."));
		if (UBharatJobSubsystem* Jobs = GetJobs())
		{
			Jobs->EndShift(GetWorker());
		}
		return;
	}
	Tell(LOCTEXT("NotPaid", "This task was not paid. Try the next one."));
}

FVector UBharatJobBase::GetTravelLocation() const
{
	const ABharatCharacter* Worker = GetWorker();
	const AActor* Vehicle = Worker ? Worker->GetCurrentVehicle() : nullptr;
	return Vehicle ? Vehicle->GetActorLocation() : (Worker ? Worker->GetActorLocation() : FVector::ZeroVector);
}

bool UBharatJobBase::HasArrived(const FVector& Target) const
{
	// Height is ignored: a delivery to a flyover's pillar or a first floor still counts at the kerb.
	const double Radius = FBharatTuning::Get(this, TEXT("jobs.arrive_radius_m")) * 100.0;
	return FVector::DistSquared2D(GetTravelLocation(), Target) <= FMath::Square(Radius);
}

bool UBharatJobBase::IsStopped() const
{
	const ABharatCharacter* Worker = GetWorker();
	const AActor* Mover = Worker && Worker->GetCurrentVehicle() ? Worker->GetCurrentVehicle() : Worker;
	const double SpeedKmh = Mover ? Mover->GetVelocity().Size() * 0.036 : 0.0;
	return SpeedKmh <= FBharatTuning::Get(this, TEXT("jobs.stopped_speed_kmh"));
}

bool UBharatJobBase::CheckTrip(const FBharatTripMeter& Trip)
{
	bharat::rules::FTravelFacts Facts;
	Facts.DistanceM = Trip.DistanceM;
	Facts.StraightLineM = Trip.StraightLineM(GetTravelLocation());
	Facts.DurationS = Trip.DurationS(NowS());
	Facts.MaxSpeedKmh = Trip.MaxSpeedKmh;
	const bharat::rules::ETaskCheck Check = bharat::rules::CheckTravelTask(Facts, CachedRow.TaskMaxPlausibleSpeedKmh, CachedRow.TaskMinDistanceM);
	if (Check != bharat::rules::ETaskCheck::Ok)
	{
		UE_LOG(LogBharatJobs, Warning, TEXT("%s trip refused: %hs (%.0f m in %.0f s, top %.0f km/h)"), *GetNameSafe(GetWorker()),
			bharat::rules::TaskCheckReason(Check), Facts.DistanceM, Facts.DurationS, Facts.MaxSpeedKmh);
		Tell(LOCTEXT("TripRefused", "This trip could not be verified and was not paid."));
		return false;
	}
	return true;
}

#undef LOCTEXT_NAMESPACE
