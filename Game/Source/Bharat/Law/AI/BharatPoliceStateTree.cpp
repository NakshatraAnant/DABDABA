// Copyright [Working title]. All rights reserved.

#include "Law/AI/BharatPoliceStateTree.h"

#include "AIController.h"
#include "Character/BharatCharacter.h"
#include "Law/AI/BharatPoliceAIController.h"
#include "StateTreeExecutionContext.h"
#include "StateTreeLinker.h"

namespace
{
	ABharatPoliceAIController* PoliceFrom(const FStateTreeExecutionContext& Context, const TStateTreeExternalDataHandle<AAIController>& Handle)
	{
		return Cast<ABharatPoliceAIController>(&Context.GetExternalData(Handle));
	}
}

bool FBharatPoliceTaskBase::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(ControllerHandle);
	return true;
}

ABharatPoliceAIController* FBharatPoliceTaskBase::GetPolice(const FStateTreeExecutionContext& Context) const
{
	return PoliceFrom(Context, ControllerHandle);
}

EStateTreeRunStatus FBharatPolicePatrolTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	ABharatPoliceAIController* Police = GetPolice(Context);
	if (!Police)
	{
		return EStateTreeRunStatus::Failed;
	}
	Police->StepPatrol();
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FBharatPoliceRespondTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	ABharatPoliceAIController* Police = GetPolice(Context);
	if (!Police || !Police->GetSuspect())
	{
		return EStateTreeRunStatus::Failed;
	}
	return Police->StepRespond() ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FBharatPolicePursueFootTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	ABharatPoliceAIController* Police = GetPolice(Context);
	if (!Police || !Police->GetSuspect())
	{
		return EStateTreeRunStatus::Failed;
	}
	return Police->StepPursueOnFoot() ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FBharatPolicePursueVehicleTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	ABharatPoliceAIController* Police = GetPolice(Context);
	if (!Police || !Police->GetSuspect() || !Police->IsDriving())
	{
		return EStateTreeRunStatus::Failed;
	}
	if (!Police->StepPursueInVehicle())
	{
		return EStateTreeRunStatus::Running;
	}
	// Stepping out changes the pawn, which restarts the tree. That must not happen inside the tree's own tick.
	Police->GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(Police, [Police]() { Police->Dismount(); }));
	return EStateTreeRunStatus::Succeeded;
}

void FBharatPolicePursueVehicleTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	ABharatPoliceAIController* Police = GetPolice(Context);
	if (Police && Police->IsDriving())
	{
		Police->HoldPosition();
	}
}

EStateTreeRunStatus FBharatPoliceArrestTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	ABharatPoliceAIController* Police = GetPolice(Context);
	if (!Police || !Police->GetSuspect())
	{
		return EStateTreeRunStatus::Failed;
	}
	return Police->StepArrest() ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FBharatPoliceEngageTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	ABharatPoliceAIController* Police = GetPolice(Context);
	if (!Police || !Police->GetSuspect())
	{
		return EStateTreeRunStatus::Failed;
	}
	if (!Police->MayUseForce())
	{
		return EStateTreeRunStatus::Succeeded;
	}
	Police->StepEngage();
	return EStateTreeRunStatus::Running;
}

void FBharatPoliceEngageTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	if (ABharatPoliceAIController* Police = GetPolice(Context))
	{
		Police->ClearFocus(EAIFocusPriority::Gameplay);
	}
}

bool FBharatPoliceCondition::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(ControllerHandle);
	return true;
}

bool FBharatPoliceCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const ABharatPoliceAIController* Police = PoliceFrom(Context, ControllerHandle);
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	bool bAnswer = false;
	if (Police)
	{
		switch (Data.Question)
		{
		case EBharatPoliceQuestion::HasSuspect: bAnswer = Police->GetSuspect() != nullptr; break;
		case EBharatPoliceQuestion::SeesSuspect: bAnswer = Police->CanSeeSuspect(); break;
		case EBharatPoliceQuestion::MayUseForce: bAnswer = Police->MayUseForce(); break;
		case EBharatPoliceQuestion::IsDriving: bAnswer = Police->IsDriving(); break;
		case EBharatPoliceQuestion::IsSuspectDriving: bAnswer = Police->IsSuspectDriving(); break;
		}
	}
	return bAnswer != Data.bInvert;
}

bool FBharatPoliceLevelCondition::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(ControllerHandle);
	return true;
}

bool FBharatPoliceLevelCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const ABharatPoliceAIController* Police = PoliceFrom(Context, ControllerHandle);
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	return Police && Police->GetSuspect() && Police->GetSuspectFirLevel() >= Data.MinFirLevel
		&& (Data.MaxDistanceM <= 0.f || Police->GetSuspectDistance() <= Data.MaxDistanceM * 100.f);
}

bool FBharatPoliceEvaluator::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(ControllerHandle);
	return true;
}

void FBharatPoliceEvaluator::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	const ABharatPoliceAIController* Police = PoliceFrom(Context, ControllerHandle);
	ABharatCharacter* Suspect = Police ? Police->GetSuspect() : nullptr;
	Data.Suspect = Suspect;
	Data.FirLevel = Suspect ? Police->GetSuspectFirLevel() : 0;
	Data.DistanceM = Suspect ? Police->GetSuspectDistance() / 100.f : 0.f;
	Data.bSeesSuspect = Suspect && Police->CanSeeSuspect();
	Data.LastKnownLocation = Suspect ? Police->GetLastKnownLocation() : FVector::ZeroVector;
}
