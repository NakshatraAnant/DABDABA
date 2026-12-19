// Copyright DABDABA. All rights reserved.

#include "World/DabdabaCrowdStateTree.h"

#include "Engine/World.h"
#include "StateTreeExecutionContext.h"
#include "World/DabdabaCrowdPedestrian.h"
#include "World/DabdabaCrowdSubsystem.h"

namespace
{
	const UDabdabaCrowdSubsystem* GetCrowd(const ADabdabaCrowdPedestrian* Pedestrian)
	{
		return Pedestrian && Pedestrian->GetWorld() ? Pedestrian->GetWorld()->GetSubsystem<UDabdabaCrowdSubsystem>() : nullptr;
	}

	EDabdabaCrowdActivity ScheduledActivity(const ADabdabaCrowdPedestrian& Pedestrian)
	{
		const UDabdabaCrowdSubsystem* Crowd = GetCrowd(&Pedestrian);
		return UDabdabaCrowdSubsystem::ActivityFor(Pedestrian.GetRoutine(), Crowd ? Crowd->GetGameHour() : 12, Crowd && Crowd->IsRaining(), Pedestrian.HasUmbrella());
	}
}

// ------------------------------------------------------------------------------------------------- walk

EStateTreeRunStatus FDabdabaCrowdWalkTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!Data.Pedestrian)
	{
		return EStateTreeRunStatus::Failed;
	}
	Data.Pedestrian->BeginActivity(Data.bFollowSchedule ? ScheduledActivity(*Data.Pedestrian) : Data.Activity);
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FDabdabaCrowdWalkTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!Data.Pedestrian)
	{
		return EStateTreeRunStatus::Failed;
	}
	return Data.Pedestrian->HasArrived() ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
}

void FDabdabaCrowdWalkTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (Data.Pedestrian)
	{
		Data.Pedestrian->StopMoving();
	}
}

// ------------------------------------------------------------------------------------------------- idle

EStateTreeRunStatus FDabdabaCrowdIdleTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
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

EStateTreeRunStatus FDabdabaCrowdIdleTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.Remaining -= DeltaTime;
	return Data.Remaining <= 0.f ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
}

// ------------------------------------------------------------------------------------------------- shelter

EStateTreeRunStatus FDabdabaCrowdShelterTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!Data.Pedestrian)
	{
		return EStateTreeRunStatus::Failed;
	}
	Data.Pedestrian->BeginActivity(EDabdabaCrowdActivity::Shelter);
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FDabdabaCrowdShelterTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	const UDabdabaCrowdSubsystem* Crowd = GetCrowd(Data.Pedestrian);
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

EStateTreeRunStatus FDabdabaCrowdFleeTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!Data.Pedestrian || !Data.Pedestrian->HasThreat())
	{
		return EStateTreeRunStatus::Failed;
	}
	Data.Pedestrian->BeginActivity(EDabdabaCrowdActivity::Flee);
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FDabdabaCrowdFleeTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	return Data.Pedestrian && Data.Pedestrian->HasThreat() ? EStateTreeRunStatus::Running : EStateTreeRunStatus::Succeeded;
}

// ------------------------------------------------------------------------------------------------- conditions

bool FDabdabaCrowdHourCondition::IsHourInRange(int32 Hour, int32 FromHour, int32 ToHour)
{
	return FromHour <= ToHour ? Hour >= FromHour && Hour < ToHour : Hour >= FromHour || Hour < ToHour;
}

bool FDabdabaCrowdHourCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	const UDabdabaCrowdSubsystem* Crowd = GetCrowd(Data.Pedestrian);
	return Crowd && IsHourInRange(Crowd->GetGameHour(), Data.FromHour, Data.ToHour);
}

bool FDabdabaCrowdRainCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	const UDabdabaCrowdSubsystem* Crowd = GetCrowd(Data.Pedestrian);
	return Crowd && Crowd->IsRaining() && !Data.Pedestrian->HasUmbrella();
}

bool FDabdabaCrowdThreatCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	return Data.Pedestrian && Data.Pedestrian->HasThreat();
}

bool FDabdabaCrowdRoutineCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	return Data.Pedestrian && Data.Pedestrian->GetRoutine() == Data.Routine;
}
