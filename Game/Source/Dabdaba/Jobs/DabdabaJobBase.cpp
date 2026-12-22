// Copyright DABDABA. All rights reserved.

#include "Jobs/DabdabaJobBase.h"

#include "Animation/DabdabaActionAnimComponent.h"
#include "Character/DabdabaCharacter.h"
#include "Engine/World.h"
#include "Jobs/DabdabaJobComponent.h"
#include "Jobs/DabdabaJobSubsystem.h"
#include "Law/DabdabaGameplayHelpers.h"

#define LOCTEXT_NAMESPACE "DabdabaJobs"

void FDabdabaTripMeter::Start(const FVector& Location, double NowS)
{
	*this = FDabdabaTripMeter();
	StartLocation = Location;
	LastLocation = Location;
	StartS = NowS;
	LastS = NowS;
	bRunning = true;
}

void FDabdabaTripMeter::Sample(const FVector& Location, double NowS, double SpeedLimitKmh, double CrashDropKmh)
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

UWorld* UDabdabaJobBase::GetWorld() const
{
	const UDabdabaJobComponent* Component = HasAnyFlags(RF_ClassDefaultObject) ? nullptr : GetComponent();
	return Component ? Component->GetWorld() : nullptr;
}

UDabdabaJobComponent* UDabdabaJobBase::GetComponent() const
{
	return Cast<UDabdabaJobComponent>(GetOuter());
}

ADabdabaCharacter* UDabdabaJobBase::GetWorker() const
{
	const UDabdabaJobComponent* Component = GetComponent();
	return Component ? Cast<ADabdabaCharacter>(Component->GetOwner()) : nullptr;
}

UDabdabaJobSubsystem* UDabdabaJobBase::GetJobs() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetSubsystem<UDabdabaJobSubsystem>() : nullptr;
}

void UDabdabaJobBase::BeginShift()
{
	if (const FDabdabaJobRow* Found = DabdabaJobs::FindJob(this, GetComponent()->GetActiveJob()))
	{
		CachedRow = *Found;
	}
	ShiftStartS = NowS();
	SetState(FDabdabaJobTaskState());
}

void UDabdabaJobBase::EndShift()
{
	SetState(FDabdabaJobTaskState());
}

void UDabdabaJobBase::TickJob(float DeltaSeconds)
{
}

void UDabdabaJobBase::HandleAction(const FDabdabaJobActionRequest& Request)
{
	Tell(LOCTEXT("WrongAction", "That is not part of this job."));
}

const FDabdabaJobRow& UDabdabaJobBase::Row() const
{
	return CachedRow;
}

void UDabdabaJobBase::SetState(const FDabdabaJobTaskState& State)
{
	GetComponent()->TaskState = State;
}

FDabdabaJobTaskState& UDabdabaJobBase::EditState()
{
	return GetComponent()->TaskState;
}

void UDabdabaJobBase::Tell(const FText& Message) const
{
	DabdabaGameplay::Notify(GetWorker(), TEXT("Jobs"), FText::FromString(CachedRow.DisplayName), Message);
}

double UDabdabaJobBase::NowS() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetTimeSeconds() : 0.0;
}

bool UDabdabaJobBase::IsCoolingDown() const
{
	return !dabdaba::rules::IsCooldownElapsed(LastReportS, NowS(), CachedRow.TaskCooldownS);
}

void UDabdabaJobBase::Report(const TSharedRef<FJsonObject>& Facts)
{
	LastReportS = NowS();
	if (UDabdabaJobSubsystem* Jobs = GetJobs())
	{
		Jobs->ReportTask(GetWorker(), GetComponent()->GetActiveJob(), Facts, FDabdabaTaskReported::CreateUObject(this, &UDabdabaJobBase::OnReported));
	}
}

void UDabdabaJobBase::OnReported(const FDabdabaJobPayment& Payment)
{
	if (Payment.bOk)
	{
		return;
	}
	// Nakama knows things this server does not (a permit, a licence suspended a minute ago). Its "no" ends the shift.
	if (Payment.Reason.Contains(TEXT("job_locked")))
	{
		Tell(LOCTEXT("Locked", "You no longer meet the requirements for this job. Shift ended."));
		if (UDabdabaJobSubsystem* Jobs = GetJobs())
		{
			Jobs->EndShift(GetWorker());
		}
		return;
	}
	Tell(LOCTEXT("NotPaid", "This task was not paid. Try the next one."));
}

FVector UDabdabaJobBase::GetTravelLocation() const
{
	const ADabdabaCharacter* Worker = GetWorker();
	const AActor* Vehicle = Worker ? Worker->GetCurrentVehicle() : nullptr;
	return Vehicle ? Vehicle->GetActorLocation() : (Worker ? Worker->GetActorLocation() : FVector::ZeroVector);
}

bool UDabdabaJobBase::HasArrived(const FVector& Target) const
{
	// Height is ignored: a delivery to a flyover's pillar or a first floor still counts at the kerb.
	const double Radius = FDabdabaTuning::Get(this, TEXT("jobs.arrive_radius_m")) * 100.0;
	return FVector::DistSquared2D(GetTravelLocation(), Target) <= FMath::Square(Radius);
}

bool UDabdabaJobBase::IsStopped() const
{
	const ADabdabaCharacter* Worker = GetWorker();
	const AActor* Mover = Worker && Worker->GetCurrentVehicle() ? Worker->GetCurrentVehicle() : Worker;
	const double SpeedKmh = Mover ? Mover->GetVelocity().Size() * 0.036 : 0.0;
	return SpeedKmh <= FDabdabaTuning::Get(this, TEXT("jobs.stopped_speed_kmh"));
}

bool UDabdabaJobBase::CheckTrip(const FDabdabaTripMeter& Trip)
{
	dabdaba::rules::FTravelFacts Facts;
	Facts.DistanceM = Trip.DistanceM;
	Facts.StraightLineM = Trip.StraightLineM(GetTravelLocation());
	Facts.DurationS = Trip.DurationS(NowS());
	Facts.MaxSpeedKmh = Trip.MaxSpeedKmh;
	const dabdaba::rules::ETaskCheck Check = dabdaba::rules::CheckTravelTask(Facts, CachedRow.TaskMaxPlausibleSpeedKmh, CachedRow.TaskMinDistanceM);
	if (Check != dabdaba::rules::ETaskCheck::Ok)
	{
		UE_LOG(LogDabdabaJobs, Warning, TEXT("%s trip refused: %hs (%.0f m in %.0f s, top %.0f km/h)"), *GetNameSafe(GetWorker()),
			dabdaba::rules::TaskCheckReason(Check), Facts.DistanceM, Facts.DurationS, Facts.MaxSpeedKmh);
		Tell(LOCTEXT("TripRefused", "This trip could not be verified and was not paid."));
		return false;
	}
	return true;
}

#undef LOCTEXT_NAMESPACE

void UDabdabaJobBase::PlayAnimation(FName ClipId) const
{
	if (ADabdabaCharacter* Worker = GetWorker())
	{
		if (UDabdabaActionAnimComponent* Actions = Worker->FindComponentByClass<UDabdabaActionAnimComponent>())
		{
			Actions->PlayFromServer(ClipId);
		}
	}
}
