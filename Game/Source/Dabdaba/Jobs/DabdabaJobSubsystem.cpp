// Copyright DABDABA. All rights reserved.

#include "Jobs/DabdabaJobSubsystem.h"

#include "Character/DabdabaCharacter.h"
#include "Character/DabdabaNeedsComponent.h"
#include "Character/DabdabaProgressionComponent.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "History/DabdabaHistorySubsystem.h"
#include "GameFramework/PlayerController.h"
#include "Jobs/DabdabaAutoDriverJob.h"
#include "Jobs/DabdabaCourierJob.h"
#include "Jobs/DabdabaDeliveryJob.h"
#include "Jobs/DabdabaGuideJob.h"
#include "Jobs/DabdabaJobComponent.h"
#include "Jobs/DabdabaMechanicJob.h"
#include "Jobs/DabdabaPoliceJob.h"
#include "Jobs/DabdabaVendorCart.h"
#include "Jobs/DabdabaVendorJob.h"
#include "Law/DabdabaArrestComponent.h"
#include "Law/DabdabaFactionComponent.h"
#include "Law/DabdabaGameplayHelpers.h"
#include "Net/DabdabaPlayerState.h"
#include "Story/DabdabaStoryComponent.h"

#define LOCTEXT_NAMESPACE "DabdabaJobs"

bool UDabdabaJobSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TSubclassOf<UDabdabaJobBase> UDabdabaJobSubsystem::GetJobClass(FName JobId)
{
	if (JobId == DabdabaJobIds::AutoDriver) return UDabdabaAutoDriverJob::StaticClass();
	if (JobId == DabdabaJobIds::Delivery) return UDabdabaDeliveryJob::StaticClass();
	if (JobId == DabdabaJobIds::Vendor) return UDabdabaVendorJob::StaticClass();
	if (JobId == DabdabaJobIds::Mechanic) return UDabdabaMechanicJob::StaticClass();
	if (JobId == DabdabaJobIds::Police) return UDabdabaPoliceJob::StaticClass();
	if (JobId == DabdabaJobIds::Courier) return UDabdabaCourierJob::StaticClass();
	if (JobId == DabdabaJobIds::Guide) return UDabdabaGuideJob::StaticClass();
	return nullptr;
}

dabdaba::rules::EJobGate UDabdabaJobSubsystem::CheckGates(const ADabdabaCharacter* Character, const FDabdabaJobRow& Row) const
{
	dabdaba::rules::FJobCandidate Candidate;
	if (const FDabdabaPlayerProfile* Profile = DabdabaGameplay::GetProfile(Character))
	{
		Candidate.Level = Profile->Level;
		Candidate.bLicenceSuspended = Profile->bLicenceSuspended;
		Candidate.StreetRep = Profile->StreetReputation;
		Candidate.CivicRep = Profile->CivicReputation;
		Candidate.bGuideLicence = Profile->GuidePlaces.Num() > 0;
		for (const EDabdabaLicenceClass Licence : Profile->Licences)
		{
			switch (Licence)
			{
			case EDabdabaLicenceClass::Mcwog: Candidate.Licences.push_back("mcwog"); break;
			case EDabdabaLicenceClass::Mcwg: Candidate.Licences.push_back("mcwg"); break;
			case EDabdabaLicenceClass::Auto: Candidate.Licences.push_back("auto"); break;
			case EDabdabaLicenceClass::Lmv: Candidate.Licences.push_back("lmv"); break;
			default: break;
			}
		}
	}
	// Live values win over the profile, which is a snapshot from the login.
	if (const UDabdabaProgressionComponent* Progression = DabdabaGameplay::GetProgression(Character))
	{
		Candidate.Level = Progression->GetLevel();
		Candidate.StreetRep = Progression->GetReputation(EDabdabaReputationAxis::Street);
		Candidate.CivicRep = Progression->GetReputation(EDabdabaReputationAxis::Civic);
	}
	if (const UDabdabaFactionComponent* Faction = UDabdabaFactionComponent::Get(Character))
	{
		Candidate.Faction = TCHAR_TO_UTF8(*UDabdabaFactionComponent::FactionId(Faction->GetFaction()));
	}
	const ADabdabaPlayerState* PlayerState = Character ? Character->GetDabdabaPlayerState() : nullptr;
	if (PlayerState && PlayerState->IsInPrologue() && Row.Id == DabdabaJobIds::AutoDriver.ToString())
	{
		// Pinto lends his auto for the prologue's fares. Nakama makes the same exception (rules.prologue_job).
		Candidate.Licences.push_back("auto");
	}
	return dabdaba::rules::CheckJobGates(DabdabaJobs::ToRequirements(Row), Candidate);
}

bool UDabdabaJobSubsystem::StartShift(ADabdabaCharacter* Character, FName JobId, FText& OutReason)
{
	UDabdabaJobComponent* Component = UDabdabaJobComponent::Get(Character);
	const FDabdabaJobRow* Row = DabdabaJobs::FindJob(this, JobId);
	const TSubclassOf<UDabdabaJobBase> JobClass = GetJobClass(JobId);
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
	const UDabdabaArrestComponent* Arrest = UDabdabaArrestComponent::Get(Character);
	if (Character->IsDowned() || (Arrest && (Arrest->IsCuffed() || Arrest->IsJailed())))
	{
		OutReason = LOCTEXT("NotNow", "You cannot start work right now.");
		return false;
	}
	if (const UDabdabaNeedsComponent* Needs = Character->GetNeeds(); Needs && Needs->IsRefusedForWork())
	{
		OutReason = LOCTEXT("Unwashed", "Wash up first. Nobody hires someone who smells like this.");
		return false;
	}
	const dabdaba::rules::EJobGate Gate = CheckGates(Character, *Row);
	if (Gate != dabdaba::rules::EJobGate::Ok)
	{
		OutReason = DabdabaJobs::GateText(Gate, *Row);
		return false;
	}
	Component->BeginJob(JobId, JobClass);
	OutReason = FText::Format(LOCTEXT("ShiftStarted", "Shift started: {0}"), FText::FromString(Row->DisplayName));
	OnShiftStarted.Broadcast(Character, JobId);
	return true;
}

bool UDabdabaJobSubsystem::CanWorkAsGuide(FName PlaceId, FText& OutReason) const
{
	const UDabdabaHistorySubsystem* History = UDabdabaHistorySubsystem::Get(this);
	if (!History)
	{
		OutReason = LOCTEXT("NoHeritage", "There are no heritage sites here.");
		return false;
	}
	return History->CanWorkAsGuide(PlaceId, OutReason);
}

void UDabdabaJobSubsystem::EndShift(ADabdabaCharacter* Character)
{
	UDabdabaJobComponent* Component = UDabdabaJobComponent::Get(Character);
	const FName JobId = Component ? Component->GetActiveJob() : NAME_None;
	if (JobId != NAME_None)
	{
		Component->FinishJob();
		OnShiftEnded.Broadcast(Character, JobId);
	}
}

FName UDabdabaJobSubsystem::GetActiveJob(const ADabdabaCharacter* Character) const
{
	const UDabdabaJobComponent* Component = UDabdabaJobComponent::Get(Character);
	return Component ? Component->GetActiveJob() : NAME_None;
}

void UDabdabaJobSubsystem::ReportTask(ADabdabaCharacter* Character, FName JobId, const TSharedRef<FJsonObject>& Facts, FDabdabaTaskReported OnDone)
{
	const FString CharacterId = DabdabaGameplay::GetCharacterId(Character);
	if (CharacterId.IsEmpty())
	{
		return;
	}
	const TSharedRef<FJsonObject> Payload = DabdabaGameplay::KeyedPayload(CharacterId);
	Payload->SetStringField(TEXT("job_id"), JobId.ToString());
	Payload->SetObjectField(TEXT("task"), Facts);
	TWeakObjectPtr<ADabdabaCharacter> WeakCharacter(Character);
	DabdabaGameplay::CallServerRpc(this, TEXT("srv_job_task"), Payload, FDabdabaRpcComplete::CreateLambda([WeakCharacter, JobId, OnDone](const FDabdabaRpcResult& Result)
	{
		FDabdabaJobPayment Payment;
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
			Result.Payload->TryGetBoolField(TEXT("capped"), Payment.bCapped);
		}
		else
		{
			UE_LOG(LogDabdabaJobs, Warning, TEXT("srv_job_task %s refused: %s"), *JobId.ToString(), *Result.Reason);
		}
		if (ADabdabaCharacter* Worker = WeakCharacter.Get())
		{
			UDabdabaProgressionComponent* Progression = DabdabaGameplay::GetProgression(Worker);
			if (Progression && Payment.bOk && Payment.Xp > 0)
			{
				Progression->AddXp(Payment.Xp);
				const FDabdabaJobRow* Row = DabdabaJobs::FindJob(Worker, JobId);
				const int64 Skill = Row ? StaticEnum<EDabdabaSkill>()->GetValueByNameString(Row->Skill) : INDEX_NONE;
				if (Skill != INDEX_NONE)
				{
					Progression->AddSkillXp(static_cast<EDabdabaSkill>(Skill), static_cast<float>(Payment.Xp));
				}
			}
			if (UDabdabaJobComponent* Component = UDabdabaJobComponent::Get(Worker))
			{
				Component->ClientTaskPaid(Payment);
			}
			UDabdabaStoryComponent* Story = Payment.bOk ? UDabdabaStoryComponent::Get(Worker) : nullptr;
			if (Story)
			{
				Story->ReportEvent(TEXT("job_task_paid"));
			}
		}
		OnDone.ExecuteIfBound(Payment);
	}));
}

void UDabdabaJobSubsystem::ReportPoliceBonus(APawn* Officer, FName Kind, const FString& Ref)
{
	const FString CharacterId = DabdabaGameplay::GetCharacterId(Officer);
	const UDabdabaFactionComponent* Faction = UDabdabaFactionComponent::Get(Officer);
	if (CharacterId.IsEmpty() || !Faction || !Faction->IsPoliceOnDuty())
	{
		return; // NPC police and off-duty officers earn nothing
	}
	const TSharedRef<FJsonObject> Payload = DabdabaGameplay::KeyedPayload(CharacterId);
	Payload->SetStringField(TEXT("kind"), Kind.ToString());
	Payload->SetStringField(TEXT("ref"), Ref.Left(80));
	TWeakObjectPtr<APawn> WeakOfficer(Officer);
	DabdabaGameplay::CallServerRpc(this, TEXT("srv_police_bonus"), Payload, FDabdabaRpcComplete::CreateLambda([WeakOfficer, Kind](const FDabdabaRpcResult& Result)
	{
		double Pay = 0.0;
		if (!Result.bOk || !Result.Payload.IsValid())
		{
			UE_LOG(LogDabdabaJobs, Warning, TEXT("srv_police_bonus %s refused: %s"), *Kind.ToString(), *Result.Reason);
		}
		else if (Result.Payload->TryGetNumberField(TEXT("pay"), Pay) && Pay > 0.0)
		{
			DabdabaGameplay::Notify(WeakOfficer.Get(), TEXT("Bank"), LOCTEXT("BonusTitle", "Duty bonus"), FText::Format(LOCTEXT("BonusBody", "\u20B9{0} added for good police work."), FText::AsNumber(FMath::RoundToInt(Pay))));
		}
	}));
}

bool UDabdabaJobSubsystem::HandleCourierSearched(APawn* Target, APawn* Officer)
{
	UDabdabaJobComponent* Component = UDabdabaJobComponent::Get(Target);
	UDabdabaCourierJob* Job = Component ? Cast<UDabdabaCourierJob>(Component->GetJob()) : nullptr;
	return Job && Job->HandleCaught(Officer);
}

void UDabdabaJobSubsystem::RegisterPoint(ADabdabaJobPoint* Point)
{
	Points.AddUnique(Point);
}

void UDabdabaJobSubsystem::UnregisterPoint(ADabdabaJobPoint* Point)
{
	Points.Remove(Point);
}

ADabdabaJobPoint* UDabdabaJobSubsystem::PickPoint(EDabdabaJobPointKind Kind, const FVector& Near, float MinM, float MaxM) const
{
	TArray<ADabdabaJobPoint*> InRange;
	ADabdabaJobPoint* Farthest = nullptr;
	double FarthestM = 0.0;
	for (const TWeakObjectPtr<ADabdabaJobPoint>& Weak : Points)
	{
		ADabdabaJobPoint* Point = Weak.Get();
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

ADabdabaJobPoint* UDabdabaJobSubsystem::FindNearestPoint(EDabdabaJobPointKind Kind, const FVector& Near, float MaxCm) const
{
	ADabdabaJobPoint* Best = nullptr;
	double BestSq = FMath::Square(static_cast<double>(MaxCm));
	for (const TWeakObjectPtr<ADabdabaJobPoint>& Weak : Points)
	{
		ADabdabaJobPoint* Point = Weak.Get();
		const double DistSq = Point && Point->Kind == Kind ? FVector::DistSquared(Point->GetActorLocation(), Near) : TNumericLimits<double>::Max();
		if (DistSq <= BestSq)
		{
			Best = Point;
			BestSq = DistSq;
		}
	}
	return Best;
}

void UDabdabaJobSubsystem::RegisterCart(ADabdabaVendorCart* Cart)
{
	Carts.AddUnique(Cart);
}

void UDabdabaJobSubsystem::UnregisterCart(ADabdabaVendorCart* Cart)
{
	Carts.Remove(Cart);
}

bool UDabdabaJobSubsystem::IsCartSpotFree(const FVector& Location) const
{
	const double SpacingCm = FDabdabaTuning::Get(this, TEXT("jobs.vendor_cart_spacing_m")) * 100.0;
	for (const TWeakObjectPtr<ADabdabaVendorCart>& Cart : Carts)
	{
		if (Cart.IsValid() && FVector::DistSquared(Cart->GetActorLocation(), Location) < FMath::Square(SpacingCm))
		{
			return false;
		}
	}
	return true;
}

#if DABDABA_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GDabdabaJobsStartCommand(
	TEXT("Dabdaba.Jobs.Start"),
	TEXT("Dabdaba.Jobs.Start <job_id>: starts a shift for every player (server). Without arguments ends all shifts."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UDabdabaJobSubsystem* Jobs = World ? World->GetSubsystem<UDabdabaJobSubsystem>() : nullptr;
		if (!Jobs)
		{
			return;
		}
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			ADabdabaCharacter* Character = DabdabaGameplay::GetCharacterFrom(It->Get() ? It->Get()->GetPawn() : nullptr);
			if (!Character)
			{
				continue;
			}
			Jobs->EndShift(Character);
			if (Args.Num() > 0)
			{
				FText Reason;
				Jobs->StartShift(Character, FName(*Args[0]), Reason);
				UE_LOG(LogDabdabaJobs, Display, TEXT("%s: %s"), *GetNameSafe(Character), *Reason.ToString());
			}
		}
	}));
#endif

#undef LOCTEXT_NAMESPACE
