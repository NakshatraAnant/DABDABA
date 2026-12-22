// Copyright DABDABA. All rights reserved.

#include "Jobs/DabdabaMechanicJob.h"

#include "Character/DabdabaCharacter.h"
#include "GameFramework/PlayerState.h"
#include "Jobs/DabdabaJobPoint.h"
#include "Jobs/DabdabaJobSubsystem.h"
#include "Law/DabdabaGameplayHelpers.h"
#include "Net/DabdabaPlayerState.h"
#include "Vehicles/DabdabaVehiclePawn.h"

#define LOCTEXT_NAMESPACE "DabdabaMechanic"

void UDabdabaMechanicJob::Reset()
{
	Target.Reset();
	Customer.Reset();
	RepairKind = NAME_None;
	Taps.Reset();
	CustomerTip = 0;
	SetState(FDabdabaJobTaskState());
}

bool UDabdabaMechanicJob::IsNearTarget() const
{
	const ADabdabaCharacter* Worker = GetWorker();
	return Worker && Target.IsValid() && !Worker->GetCurrentVehicle()
		&& FVector::Dist(Worker->GetActorLocation(), Target->GetActorLocation()) <= FDabdabaTuning::Get(this, TEXT("jobs.mechanic_range_cm"));
}

void UDabdabaMechanicJob::HandleAction(const FDabdabaJobActionRequest& Request)
{
	switch (Request.Action)
	{
	case EDabdabaJobAction::StartRepair:
		Propose(Request.Target, Request.Arg);
		break;
	case EDabdabaJobAction::MinigameTap:
		// A tap carries the client's server-clock time, which hides latency. Anything not from this moment is ignored.
		if (EditState().Stage == EDabdabaJobStage::Minigame && FMath::Abs(NowS() - Request.Value) <= 0.5 && Taps.Num() < EditState().MinigameSteps.Num())
		{
			Taps.Add(Request.Value);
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

void UDabdabaMechanicJob::Propose(AActor* InTarget, FName Kind)
{
	if (EditState().Stage != EDabdabaJobStage::Idle)
	{
		return;
	}
	if (IsCoolingDown())
	{
		Tell(LOCTEXT("Cooldown", "Clean your tools first."));
		return;
	}
	ADabdabaVehiclePawn* Vehicle = Cast<ADabdabaVehiclePawn>(InTarget);
	const ADabdabaJobPoint* Bay = Cast<ADabdabaJobPoint>(InTarget);
	Target = InTarget;
	if ((!Vehicle && (!Bay || Bay->Kind != EDabdabaJobPointKind::RepairBay)) || !IsNearTarget())
	{
		Reset();
		Tell(LOCTEXT("NoTarget", "Stand next to the vehicle or the repair bay."));
		return;
	}
	if (Bay)
	{
		// The NPC customer decides what is broken, so a mechanic cannot always pick the best-paid repair.
		Kind = DabdabaJobs::RepairKinds()[FMath::RandHelper(DabdabaJobs::RepairKinds().Num())];
	}
	if (DabdabaJobs::RepairBasePay(Row(), Kind) <= 0)
	{
		Reset();
		Tell(LOCTEXT("BadKind", "You do not know that repair."));
		return;
	}
	RepairKind = Kind;
	if (Bay)
	{
		StartMinigame();
		return;
	}
	// A real vehicle belongs to somebody. The person in the driving seat is the customer; a parked car needs its owner inside.
	ADabdabaCharacter* Driver = Vehicle->GetDriver();
	if (!Driver || Driver == GetWorker() || !DabdabaGameplay::IsPlayerPawn(Driver))
	{
		Reset();
		Tell(LOCTEXT("NoCustomer", "Ask the vehicle's driver to sit in it so they can agree to the repair."));
		return;
	}
	Customer = Driver;
	ProposedS = NowS();
	EditState().Stage = EDabdabaJobStage::AwaitingApproval;
	EditState().Instruction = LOCTEXT("Waiting", "Waiting for the customer to agree");
	DabdabaGameplay::Notify(Driver, TEXT("Jobs"), LOCTEXT("ProposalTitle", "Repair offer"),
		FText::Format(LOCTEXT("ProposalBody", "A mechanic offers this repair: {0}. Agree from the Jobs app. You only pay a tip, if you want to."), FText::FromString(Kind.ToString().Replace(TEXT("_"), TEXT(" ")))));
}

bool UDabdabaMechanicJob::ApproveByCustomer(ADabdabaCharacter* InCustomer, int32 Tip)
{
	if (EditState().Stage != EDabdabaJobStage::AwaitingApproval || !InCustomer || Customer.Get() != InCustomer || !IsNearTarget())
	{
		return false;
	}
	CustomerTip = FMath::Clamp(Tip, 0, Row().TaskPlayerCustomerTipMax);
	StartMinigame();
	return true;
}

void UDabdabaMechanicJob::StartMinigame()
{
	WorkStartS = NowS();
	Taps.Reset();
	PlayAnimation(RepairKind == TEXT("puncture") ? FName(TEXT("job_mech_puncture")) : RepairKind == TEXT("body_panel") ? FName(TEXT("job_mech_slide_under")) : FName(TEXT("job_mech_bonnet")));
	const int32 Steps = FMath::Clamp(FDabdabaTuning::GetInt(this, TEXT("jobs.mechanic_steps")), 1, 20);
	const double Interval = FMath::Max(0.5f, FDabdabaTuning::Get(this, TEXT("jobs.mechanic_step_interval_s")));
	FDabdabaJobTaskState State;
	State.Stage = EDabdabaJobStage::Minigame;
	State.Instruction = LOCTEXT("Tap", "Tap on each beat");
	double Beat = WorkStartS + 2.0; // time to read the screen
	for (int32 Index = 0; Index < Steps; ++Index)
	{
		State.MinigameSteps.Add(Beat);
		Beat += Interval * FMath::FRandRange(0.8f, 1.4f); // uneven, so a fixed-rate macro scores badly
	}
	SetState(State);
}

double UDabdabaMechanicJob::ScoreTaps(const TArray<double>& Beats, const TArray<double>& InTaps, double WindowS)
{
	TArray<double> Left = InTaps;
	std::vector<double> Scores;
	for (const double Beat : Beats)
	{
		int32 Best = INDEX_NONE;
		for (int32 Index = 0; Index < Left.Num(); ++Index)
		{
			if (Best == INDEX_NONE || FMath::Abs(Left[Index] - Beat) < FMath::Abs(Left[Best] - Beat))
			{
				Best = Index;
			}
		}
		const double Score = Best == INDEX_NONE ? 0.0 : dabdaba::rules::ScoreMinigameStep(Beat, Left[Best], WindowS);
		if (Score > 0.0)
		{
			Left.RemoveAt(Best);
		}
		Scores.push_back(Score);
	}
	return dabdaba::rules::MinigameScore(Scores) * 100.0;
}

void UDabdabaMechanicJob::TickJob(float DeltaSeconds)
{
	const EDabdabaJobStage Stage = EditState().Stage;
	if (Stage == EDabdabaJobStage::AwaitingApproval && (!IsNearTarget() || !Customer.IsValid() || NowS() - ProposedS > FDabdabaTuning::Get(this, TEXT("jobs.fare_offer_timeout_s"))))
	{
		Reset();
		Tell(LOCTEXT("NoAnswer", "The customer did not agree."));
	}
	else if (Stage == EDabdabaJobStage::Minigame)
	{
		if (!IsNearTarget())
		{
			Reset();
			Tell(LOCTEXT("LeftWork", "You left the repair unfinished."));
		}
		// One second after the last beat, so a late tap still arrives.
		else if (NowS() > EditState().MinigameSteps.Last() + 1.0)
		{
			Finish();
		}
	}
}

void UDabdabaMechanicJob::Finish()
{
	const double Score = ScoreTaps(EditState().MinigameSteps, Taps, FDabdabaTuning::Get(this, TEXT("jobs.mechanic_window_s")));
	const FString CustomerId = DabdabaGameplay::GetCharacterId(Customer.Get());
	const TSharedRef<FJsonObject> Facts = MakeShared<FJsonObject>();
	Facts->SetStringField(TEXT("repair_kind"), RepairKind.ToString());
	Facts->SetNumberField(TEXT("minigame_score"), FMath::RoundToDouble(Score));
	Facts->SetNumberField(TEXT("duration_s"), NowS() - WorkStartS);
	Facts->SetStringField(TEXT("customer"), CustomerId.IsEmpty() ? TEXT("npc") : TEXT("player"));
	if (!CustomerId.IsEmpty())
	{
		Facts->SetStringField(TEXT("customer_character_id"), CustomerId);
		Facts->SetNumberField(TEXT("tip"), CustomerTip);
	}
	Report(Facts);

	// The vehicle system owns damage. ApplyRepair(FName RepairKind) is its Blueprint-callable entry point (Shared-file
	// request); looking it up by name keeps this job independent of when that function lands.
	if (AActor* Vehicle = Cast<ADabdabaVehiclePawn>(Target.Get()))
	{
		if (UFunction* Apply = Vehicle->FindFunction(TEXT("ApplyRepair")); Apply && Apply->ParmsSize == sizeof(FName))
		{
			FName Param = RepairKind;
			Vehicle->ProcessEvent(Apply, &Param);
		}
		else
		{
			UE_LOG(LogDabdabaJobs, Warning, TEXT("%s has no ApplyRepair(FName): the repair was paid but changed nothing"), *Vehicle->GetName());
		}
	}
	Tell(FText::Format(LOCTEXT("Done", "Repair finished. Quality: {0}%"), FMath::RoundToInt(Score)));
	Reset();
}

#undef LOCTEXT_NAMESPACE
