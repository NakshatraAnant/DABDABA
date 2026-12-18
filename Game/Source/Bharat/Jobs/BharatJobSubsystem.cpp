// Copyright [Working title]. All rights reserved.

#include "Jobs/BharatJobSubsystem.h"

#include "Character/BharatCharacter.h"
#include "Character/BharatNeedsComponent.h"
#include "Character/BharatProgressionComponent.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "History/BharatHistorySubsystem.h"
#include "GameFramework/PlayerController.h"
#include "Jobs/BharatAutoDriverJob.h"
#include "Jobs/BharatCourierJob.h"
#include "Jobs/BharatDeliveryJob.h"
#include "Jobs/BharatJobComponent.h"
#include "Jobs/BharatMechanicJob.h"
#include "Jobs/BharatPoliceJob.h"
#include "Jobs/BharatVendorCart.h"
#include "Jobs/BharatVendorJob.h"
#include "Law/BharatArrestComponent.h"
#include "Law/BharatFactionComponent.h"
#include "Law/BharatGameplayHelpers.h"
#include "Net/BharatPlayerState.h"

#define LOCTEXT_NAMESPACE "BharatJobs"

bool UBharatJobSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TSubclassOf<UBharatJobBase> UBharatJobSubsystem::GetJobClass(FName JobId)
{
	if (JobId == BharatJobIds::AutoDriver) return UBharatAutoDriverJob::StaticClass();
	if (JobId == BharatJobIds::Delivery) return UBharatDeliveryJob::StaticClass();
	if (JobId == BharatJobIds::Vendor) return UBharatVendorJob::StaticClass();
	if (JobId == BharatJobIds::Mechanic) return UBharatMechanicJob::StaticClass();
	if (JobId == BharatJobIds::Police) return UBharatPoliceJob::StaticClass();
	if (JobId == BharatJobIds::Courier) return UBharatCourierJob::StaticClass();
	return nullptr;
}

bharat::rules::EJobGate UBharatJobSubsystem::CheckGates(const ABharatCharacter* Character, const FBharatJobRow& Row) const
{
	bharat::rules::FJobCandidate Candidate;
	if (const FBharatPlayerProfile* Profile = BharatGameplay::GetProfile(Character))
	{
		Candidate.Level = Profile->Level;
		Candidate.bLicenceSuspended = Profile->bLicenceSuspended;
		Candidate.StreetRep = Profile->StreetReputation;
		Candidate.CivicRep = Profile->CivicReputation;
		for (const EBharatLicenceClass Licence : Profile->Licences)
		{
			switch (Licence)
			{
			case EBharatLicenceClass::Mcwog: Candidate.Licences.push_back("mcwog"); break;
			case EBharatLicenceClass::Mcwg: Candidate.Licences.push_back("mcwg"); break;
			case EBharatLicenceClass::Auto: Candidate.Licences.push_back("auto"); break;
			case EBharatLicenceClass::Lmv: Candidate.Licences.push_back("lmv"); break;
			default: break;
			}
		}
	}
	// Live values win over the profile, which is a snapshot from the login.
	if (const UBharatProgressionComponent* Progression = BharatGameplay::GetProgression(Character))
	{
		Candidate.Level = Progression->GetLevel();
		Candidate.StreetRep = Progression->GetReputation(EBharatReputationAxis::Street);
		Candidate.CivicRep = Progression->GetReputation(EBharatReputationAxis::Civic);
	}
	if (const UBharatFactionComponent* Faction = UBharatFactionComponent::Get(Character))
	{
		Candidate.Faction = TCHAR_TO_UTF8(*UBharatFactionComponent::FactionId(Faction->GetFaction()));
	}
	return bharat::rules::CheckJobGates(BharatJobs::ToRequirements(Row), Candidate);
}

bool UBharatJobSubsystem::StartShift(ABharatCharacter* Character, FName JobId, FText& OutReason)
{
	UBharatJobComponent* Component = UBharatJobComponent::Get(Character);
	const FBharatJobRow* Row = BharatJobs::FindJob(this, JobId);
	const TSubclassOf<UBharatJobBase> JobClass = GetJobClass(JobId);
	if (!Component || !Row || !JobClass)
	{
		OutReason = LOCTEXT("UnknownJob", "This job is not available.");
		return false;
	}
	if (Component->GetActiveJob() != NAME_None)
	{
		OutReason = LOCTEXT("AlreadyWorking", "Finish your current shift first.");
		return false;
	}
	const UBharatArrestComponent* Arrest = UBharatArrestComponent::Get(Character);
	if (Character->IsDowned() || (Arrest && (Arrest->IsCuffed() || Arrest->IsJailed())))
	{
		OutReason = LOCTEXT("NotNow", "You cannot start work right now.");
		return false;
	}
	if (const UBharatNeedsComponent* Needs = Character->GetNeeds(); Needs && Needs->IsRefusedForWork())
	{
		OutReason = LOCTEXT("Unwashed", "Wash up first. Nobody hires someone who smells like this.");
		return false;
	}
	const bharat::rules::EJobGate Gate = CheckGates(Character, *Row);
	if (Gate != bharat::rules::EJobGate::Ok)
	{
		OutReason = BharatJobs::GateText(Gate, *Row);
		return false;
	}
	Component->BeginJob(JobId, JobClass);
	OutReason = FText::Format(LOCTEXT("ShiftStarted", "Shift started: {0}"), FText::FromString(Row->DisplayName));
	OnShiftStarted.Broadcast(Character, JobId);
	return true;
}

bool UBharatJobSubsystem::CanWorkAsGuide(FName PlaceId, FText& OutReason) const
{
	const UBharatHistorySubsystem* History = UBharatHistorySubsystem::Get(this);
	if (!History)
	{
		OutReason = LOCTEXT("NoHeritage", "There are no heritage sites here.");
		return false;
	}
	return History->CanWorkAsGuide(PlaceId, OutReason);
}

void UBharatJobSubsystem::EndShift(ABharatCharacter* Character)
{
	UBharatJobComponent* Component = UBharatJobComponent::Get(Character);
	const FName JobId = Component ? Component->GetActiveJob() : NAME_None;
	if (JobId != NAME_None)
	{
		Component->FinishJob();
		OnShiftEnded.Broadcast(Character, JobId);
	}
}

FName UBharatJobSubsystem::GetActiveJob(const ABharatCharacter* Character) const
{
	const UBharatJobComponent* Component = UBharatJobComponent::Get(Character);
	return Component ? Component->GetActiveJob() : NAME_None;
}

void UBharatJobSubsystem::ReportTask(ABharatCharacter* Character, FName JobId, const TSharedRef<FJsonObject>& Facts, FBharatTaskReported OnDone)
{
	const FString CharacterId = BharatGameplay::GetCharacterId(Character);
	if (CharacterId.IsEmpty())
	{
		return;
	}
	const TSharedRef<FJsonObject> Payload = BharatGameplay::KeyedPayload(CharacterId);
	Payload->SetStringField(TEXT("job_id"), JobId.ToString());
	Payload->SetObjectField(TEXT("task"), Facts);
	TWeakObjectPtr<ABharatCharacter> WeakCharacter(Character);
	BharatGameplay::CallServerRpc(this, TEXT("srv_job_task"), Payload, FBharatRpcComplete::CreateLambda([WeakCharacter, JobId, OnDone](const FBharatRpcResult& Result)
	{
		FBharatJobPayment Payment;
		Payment.JobId = JobId;
		Payment.bOk = Result.bOk;
		Payment.Reason = Result.Reason;
		if (Result.bOk && Result.Payload.IsValid())
		{
			double Number = 0.0;
			if (Result.Payload->TryGetNumberField(TEXT("pay"), Number)) Payment.Pay = FMath::RoundToInt64(Number);
			if (Result.Payload->TryGetNumberField(TEXT("tip"), Number)) Payment.Tip = FMath::RoundToInt64(Number);
			if (Result.Payload->TryGetNumberField(TEXT("player_tip"), Number)) Payment.Tip += FMath::RoundToInt64(Number);
			if (Result.Payload->TryGetNumberField(TEXT("xp"), Number)) Payment.Xp = FMath::RoundToInt32(Number);
			if (Result.Payload->TryGetNumberField(TEXT("xp_bonus"), Number)) Payment.XpBonus = FMath::RoundToInt32(Number);
			Result.Payload->TryGetBoolField(TEXT("capped"), Payment.bCapped);
		}
		else
		{
			UE_LOG(LogBharatJobs, Warning, TEXT("srv_job_task %s refused: %s"), *JobId.ToString(), *Result.Reason);
		}
		if (ABharatCharacter* Worker = WeakCharacter.Get())
		{
			UBharatProgressionComponent* Progression = BharatGameplay::GetProgression(Worker);
			if (Progression && Payment.bOk && Payment.Xp > 0)
			{
				Progression->AddXp(Payment.Xp + Payment.XpBonus);
				const FBharatJobRow* Row = BharatJobs::FindJob(Worker, JobId);
				const int64 Skill = Row ? StaticEnum<EBharatSkill>()->GetValueByNameString(Row->Skill) : INDEX_NONE;
				if (Skill != INDEX_NONE)
				{
					Progression->AddSkillXp(static_cast<EBharatSkill>(Skill), static_cast<float>(Payment.Xp));
				}
			}
			if (UBharatJobComponent* Component = UBharatJobComponent::Get(Worker))
			{
				Component->ClientTaskPaid(Payment);
			}
		}
		OnDone.ExecuteIfBound(Payment);
	}));
}

void UBharatJobSubsystem::ReportPoliceBonus(APawn* Officer, FName Kind, const FString& Ref)
{
	const FString CharacterId = BharatGameplay::GetCharacterId(Officer);
	const UBharatFactionComponent* Faction = UBharatFactionComponent::Get(Officer);
	if (CharacterId.IsEmpty() || !Faction || !Faction->IsPoliceOnDuty())
	{
		return; // NPC police and off-duty officers earn nothing
	}
	const TSharedRef<FJsonObject> Payload = BharatGameplay::KeyedPayload(CharacterId);
	Payload->SetStringField(TEXT("kind"), Kind.ToString());
	Payload->SetStringField(TEXT("ref"), Ref.Left(80));
	TWeakObjectPtr<APawn> WeakOfficer(Officer);
	BharatGameplay::CallServerRpc(this, TEXT("srv_police_bonus"), Payload, FBharatRpcComplete::CreateLambda([WeakOfficer, Kind](const FBharatRpcResult& Result)
	{
		double Pay = 0.0;
		if (!Result.bOk || !Result.Payload.IsValid())
		{
			UE_LOG(LogBharatJobs, Warning, TEXT("srv_police_bonus %s refused: %s"), *Kind.ToString(), *Result.Reason);
		}
		else if (Result.Payload->TryGetNumberField(TEXT("pay"), Pay) && Pay > 0.0)
		{
			BharatGameplay::Notify(WeakOfficer.Get(), TEXT("Bank"), LOCTEXT("BonusTitle", "Duty bonus"), FText::Format(LOCTEXT("BonusBody", "\u20B9{0} added for good police work."), FText::AsNumber(FMath::RoundToInt(Pay))));
		}
	}));
}

bool UBharatJobSubsystem::HandleCourierSearched(APawn* Target, APawn* Officer)
{
	UBharatJobComponent* Component = UBharatJobComponent::Get(Target);
	UBharatCourierJob* Job = Component ? Cast<UBharatCourierJob>(Component->GetJob()) : nullptr;
	return Job && Job->HandleCaught(Officer);
}

void UBharatJobSubsystem::RegisterPoint(ABharatJobPoint* Point)
{
	Points.AddUnique(Point);
}

void UBharatJobSubsystem::UnregisterPoint(ABharatJobPoint* Point)
{
	Points.Remove(Point);
}

ABharatJobPoint* UBharatJobSubsystem::PickPoint(EBharatJobPointKind Kind, const FVector& Near, float MinM, float MaxM) const
{
	TArray<ABharatJobPoint*> InRange;
	ABharatJobPoint* Farthest = nullptr;
	double FarthestM = 0.0;
	for (const TWeakObjectPtr<ABharatJobPoint>& Weak : Points)
	{
		ABharatJobPoint* Point = Weak.Get();
		if (!Point || Point->Kind != Kind)
		{
			continue;
		}
		const double DistanceM = FVector::Dist(Point->GetActorLocation(), Near) / 100.0;
		if (DistanceM >= MinM && DistanceM <= MaxM)
		{
			InRange.Add(Point);
		}
		if (DistanceM <= MaxM && DistanceM > FarthestM)
		{
			Farthest = Point;
			FarthestM = DistanceM;
		}
	}
	return InRange.Num() > 0 ? InRange[FMath::RandHelper(InRange.Num())] : Farthest;
}

ABharatJobPoint* UBharatJobSubsystem::FindNearestPoint(EBharatJobPointKind Kind, const FVector& Near, float MaxCm) const
{
	ABharatJobPoint* Best = nullptr;
	double BestSq = FMath::Square(static_cast<double>(MaxCm));
	for (const TWeakObjectPtr<ABharatJobPoint>& Weak : Points)
	{
		ABharatJobPoint* Point = Weak.Get();
		const double DistSq = Point && Point->Kind == Kind ? FVector::DistSquared(Point->GetActorLocation(), Near) : TNumericLimits<double>::Max();
		if (DistSq <= BestSq)
		{
			Best = Point;
			BestSq = DistSq;
		}
	}
	return Best;
}

void UBharatJobSubsystem::RegisterCart(ABharatVendorCart* Cart)
{
	Carts.AddUnique(Cart);
}

void UBharatJobSubsystem::UnregisterCart(ABharatVendorCart* Cart)
{
	Carts.Remove(Cart);
}

bool UBharatJobSubsystem::IsCartSpotFree(const FVector& Location) const
{
	const double SpacingCm = FBharatTuning::Get(this, TEXT("jobs.vendor_cart_spacing_m")) * 100.0;
	for (const TWeakObjectPtr<ABharatVendorCart>& Cart : Carts)
	{
		if (Cart.IsValid() && FVector::DistSquared(Cart->GetActorLocation(), Location) < FMath::Square(SpacingCm))
		{
			return false;
		}
	}
	return true;
}

#if BHARAT_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GBharatJobsStartCommand(
	TEXT("Bharat.Jobs.Start"),
	TEXT("Bharat.Jobs.Start <job_id>: starts a shift for every player (server). Without arguments ends all shifts."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UBharatJobSubsystem* Jobs = World ? World->GetSubsystem<UBharatJobSubsystem>() : nullptr;
		if (!Jobs)
		{
			return;
		}
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			ABharatCharacter* Character = BharatGameplay::GetCharacterFrom(It->Get() ? It->Get()->GetPawn() : nullptr);
			if (!Character)
			{
				continue;
			}
			Jobs->EndShift(Character);
			if (Args.Num() > 0)
			{
				FText Reason;
				Jobs->StartShift(Character, FName(*Args[0]), Reason);
				UE_LOG(LogBharatJobs, Display, TEXT("%s: %s"), *GetNameSafe(Character), *Reason.ToString());
			}
		}
	}));
#endif

#undef LOCTEXT_NAMESPACE
