// Copyright [Working title]. All rights reserved.

#include "World/BharatCrowdStateTree.h"

#include "Engine/World.h"
#include "StateTreeExecutionContext.h"
#include "World/BharatCrowdPedestrian.h"
#include "World/BharatCrowdSubsystem.h"

namespace
{
	const UBharatCrowdSubsystem* GetCrowd(const ABharatCrowdPedestrian* Pedestrian)
	{
		return Pedestrian && Pedestrian->GetWorld() ? Pedestrian->GetWorld()->GetSubsystem<UBharatCrowdSubsystem>() : nullptr;
	}

	EBharatCrowdActivity ScheduledActivity(const ABharatCrowdPedestrian& Pedestrian)
	{
		const UBharatCrowdSubsystem* Crowd = GetCrowd(&Pedestrian);
		return UBharatCrowdSubsystem::ActivityFor(Pedestrian.GetRoutine(), Crowd ? Crowd->GetGameHour() : 12, Crowd && Crowd->IsRaining(), Pedestrian.HasUmbrella());
	}
}

// ------------------------------------------------------------------------------------------------- walk

EStateTreeRunStatus FBharatCrowdWalkTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!Data.Pedestrian)
	{
		return EStateTreeRunStatus::Failed;
	}
	Data.Pedestrian->BeginActivity(Data.bFollowSchedule ? ScheduledActivity(*Data.Pedestrian) : Data.Activity);
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FBharatCrowdWalkTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!Data.Pedestrian)
	{
		return EStateTreeRunStatus::Failed;
	}
	return Data.Pedestrian->HasArrived() ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
}

void FBharatCrowdWalkTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (Data.Pedestrian)
	{
		Data.Pedestrian->StopMoving();
	}
}

// ------------------------------------------------------------------------------------------------- idle

EStateTreeRunStatus FBharatCrowdIdleTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!Data.Pedestrian)
	{
		return EStateTreeRunStatus::Failed;
	}
	Data.Pedestrian->StopMoving();
	Data.Remaining = FMath::FRandRange(FMath::Min(Data.MinSeconds, Data.MaxSeconds), FMath::Max(Data.MinSeconds, Data.MaxSeconds));
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FBharatCrowdIdleTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.Remaining -= DeltaTime;
	return Data.Remaining <= 0.f ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
}

// ------------------------------------------------------------------------------------------------- shelter

EStateTreeRunStatus FBharatCrowdShelterTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!Data.Pedestrian)
	{
		return EStateTreeRunStatus::Failed;
	}
	Data.Pedestrian->BeginActivity(EBharatCrowdActivity::Shelter);
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FBharatCrowdShelterTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	const UBharatCrowdSubsystem* Crowd = GetCrowd(Data.Pedestrian);
	if (!Crowd)
	{
		return EStateTreeRunStatus::Failed;
	}
	if (!Crowd->IsRaining())
	{
		return EStateTreeRunStatus::Succeeded;
	}
	if (Data.Pedestrian->HasArrived())
	{
		Data.Pedestrian->StopMoving();
	}
	return EStateTreeRunStatus::Running;
}

// ------------------------------------------------------------------------------------------------- flee

EStateTreeRunStatus FBharatCrowdFleeTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!Data.Pedestrian || !Data.Pedestrian->HasThreat())
	{
		return EStateTreeRunStatus::Failed;
	}
	Data.Pedestrian->BeginActivity(EBharatCrowdActivity::Flee);
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FBharatCrowdFleeTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	return Data.Pedestrian && Data.Pedestrian->HasThreat() ? EStateTreeRunStatus::Running : EStateTreeRunStatus::Succeeded;
}

// ------------------------------------------------------------------------------------------------- conditions

bool FBharatCrowdHourCondition::IsHourInRange(int32 Hour, int32 FromHour, int32 ToHour)
{
	return FromHour <= ToHour ? Hour >= FromHour && Hour < ToHour : Hour >= FromHour || Hour < ToHour;
}

bool FBharatCrowdHourCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	const UBharatCrowdSubsystem* Crowd = GetCrowd(Data.Pedestrian);
	return Crowd && IsHourInRange(Crowd->GetGameHour(), Data.FromHour, Data.ToHour);
}

bool FBharatCrowdRainCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	const UBharatCrowdSubsystem* Crowd = GetCrowd(Data.Pedestrian);
	return Crowd && Crowd->IsRaining() && !Data.Pedestrian->HasUmbrella();
}

bool FBharatCrowdThreatCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	return Data.Pedestrian && Data.Pedestrian->HasThreat();
}

bool FBharatCrowdRoutineCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	return Data.Pedestrian && Data.Pedestrian->GetRoutine() == Data.Routine;
}
