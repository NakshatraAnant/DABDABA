// Copyright DABDABA. All rights reserved.

#include "Law/AI/DabdabaPoliceStateTree.h"

#include "AIController.h"
#include "Character/DabdabaCharacter.h"
#include "Law/AI/DabdabaPoliceAIController.h"
#include "StateTreeExecutionContext.h"
#include "StateTreeLinker.h"

namespace
{
	ADabdabaPoliceAIController* PoliceFrom(const FStateTreeExecutionContext& Context, const TStateTreeExternalDataHandle<AAIController>& Handle)
	{
		return Cast<ADabdabaPoliceAIController>(&Context.GetExternalData(Handle));
	}
}

bool FDabdabaPoliceTaskBase::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(ControllerHandle);
	return true;
}

ADabdabaPoliceAIController* FDabdabaPoliceTaskBase::GetPolice(const FStateTreeExecutionContext& Context) const
{
	return PoliceFrom(Context, ControllerHandle);
}

EStateTreeRunStatus FDabdabaPolicePatrolTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	ADabdabaPoliceAIController* Police = GetPolice(Context);
	if (!Police)
	{
		return EStateTreeRunStatus::Failed;
	}
	Police->StepPatrol();
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FDabdabaPoliceRespondTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	ADabdabaPoliceAIController* Police = GetPolice(Context);
	if (!Police || !Police->GetSuspect())
	{
		return EStateTreeRunStatus::Failed;
	}
	return Police->StepRespond() ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FDabdabaPolicePursueFootTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	ADabdabaPoliceAIController* Police = GetPolice(Context);
	if (!Police || !Police->GetSuspect())
	{
		return EStateTreeRunStatus::Failed;
	}
	return Police->StepPursueOnFoot() ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FDabdabaPolicePursueVehicleTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	ADabdabaPoliceAIController* Police = GetPolice(Context);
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

void FDabdabaPolicePursueVehicleTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	ADabdabaPoliceAIController* Police = GetPolice(Context);
	if (Police && Police->IsDriving())
	{
		Police->HoldPosition();
	}
}

EStateTreeRunStatus FDabdabaPoliceArrestTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	ADabdabaPoliceAIController* Police = GetPolice(Context);
	if (!Police || !Police->GetSuspect())
	{
		return EStateTreeRunStatus::Failed;
	}
	return Police->StepArrest() ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FDabdabaPoliceEngageTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	ADabdabaPoliceAIController* Police = GetPolice(Context);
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

void FDabdabaPoliceEngageTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	if (ADabdabaPoliceAIController* Police = GetPolice(Context))
	{
		Police->ClearFocus(EAIFocusPriority::Gameplay);
	}
}

bool FDabdabaPoliceCondition::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(ControllerHandle);
	return true;
}

bool FDabdabaPoliceCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const ADabdabaPoliceAIController* Police = PoliceFrom(Context, ControllerHandle);
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	bool bAnswer = false;
	if (Police)
	{
		switch (Data.Question)
		{
		case EDabdabaPoliceQuestion::HasSuspect: bAnswer = Police->GetSuspect() != nullptr; break;
		case EDabdabaPoliceQuestion::SeesSuspect: bAnswer = Police->CanSeeSuspect(); break;
		case EDabdabaPoliceQuestion::MayUseForce: bAnswer = Police->MayUseForce(); break;
		case EDabdabaPoliceQuestion::IsDriving: bAnswer = Police->IsDriving(); break;
		case EDabdabaPoliceQuestion::IsSuspectDriving: bAnswer = Police->IsSuspectDriving(); break;
		}
	}
	return bAnswer != Data.bInvert;
}

bool FDabdabaPoliceLevelCondition::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(ControllerHandle);
	return true;
}

bool FDabdabaPoliceLevelCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const ADabdabaPoliceAIController* Police = PoliceFrom(Context, ControllerHandle);
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	return Police && Police->GetSuspect() && Police->GetSuspectFirLevel() >= Data.MinFirLevel
		&& (Data.MaxDistanceM <= 0.f || Police->GetSuspectDistance() <= Data.MaxDistanceM * 100.f);
}

bool FDabdabaPoliceEvaluator::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(ControllerHandle);
	return true;
}

void FDabdabaPoliceEvaluator::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	const ADabdabaPoliceAIController* Police = PoliceFrom(Context, ControllerHandle);
	ADabdabaCharacter* Suspect = Police ? Police->GetSuspect() : nullptr;
	Data.Suspect = Suspect;
	Data.FirLevel = Suspect ? Police->GetSuspectFirLevel() : 0;
	Data.DistanceM = Suspect ? Police->GetSuspectDistance() / 100.f : 0.f;
	Data.bSeesSuspect = Suspect && Police->CanSeeSuspect();
	Data.LastKnownLocation = Suspect ? Police->GetLastKnownLocation() : FVector::ZeroVector;
}
