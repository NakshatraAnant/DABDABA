// Copyright DABDABA. All rights reserved.
//
// State Tree nodes for pedestrian routines (schema and tree layout in docs/manual/WS-E.md). Every node takes the
// pedestrian from the tree's context actor. The C++ routine in ADabdabaCrowdPedestrian follows the same schedule.

#pragma once

#include "CoreMinimal.h"
#include "StateTreeConditionBase.h"
#include "StateTreeTaskBase.h"
#include "World/DabdabaTrafficTypes.h"

#include "DabdabaCrowdStateTree.generated.h"

class ADabdabaCrowdPedestrian;

USTRUCT()
struct DABDABA_API FDabdabaCrowdNodeData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Context")
	TObjectPtr<ADabdabaCrowdPedestrian> Pedestrian = nullptr;
};

// ------------------------------------------------------------------------------------------------- tasks

USTRUCT()
struct DABDABA_API FDabdabaCrowdWalkData : public FDabdabaCrowdNodeData
{
	GENERATED_BODY()

	/** Use the routine's own schedule; otherwise walk for Activity. */
	UPROPERTY(EditAnywhere, Category = "Parameter")
	bool bFollowSchedule = true;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	EDabdabaCrowdActivity Activity = EDabdabaCrowdActivity::Wander;
};

/** Walks to the place the routine wants to be. Succeeds on arrival. */
USTRUCT(meta = (DisplayName = "Walk To Routine Goal", Category = "Dabdaba|Crowd"))
struct DABDABA_API FDabdabaCrowdWalkTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FDabdabaCrowdWalkData;

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

USTRUCT()
struct DABDABA_API FDabdabaCrowdIdleData : public FDabdabaCrowdNodeData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter")
	float MinSeconds = 4.f;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	float MaxSeconds = 12.f;

	UPROPERTY()
	float Remaining = 0.f;
};

/** Stands still for a while (a vendor at the stall, a chat, waiting). */
USTRUCT(meta = (DisplayName = "Idle", Category = "Dabdaba|Crowd"))
struct DABDABA_API FDabdabaCrowdIdleTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FDabdabaCrowdIdleData;

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
};

/** Goes to the nearest footpath shelter and stays there until it stops raining. */
USTRUCT(meta = (DisplayName = "Seek Shelter", Category = "Dabdaba|Crowd"))
struct DABDABA_API FDabdabaCrowdShelterTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FDabdabaCrowdNodeData;

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
};

/** Runs from the last threat until it has passed. */
USTRUCT(meta = (DisplayName = "Flee", Category = "Dabdaba|Crowd"))
struct DABDABA_API FDabdabaCrowdFleeTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FDabdabaCrowdNodeData;

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
};

// ------------------------------------------------------------------------------------------------- conditions

USTRUCT()
struct DABDABA_API FDabdabaCrowdHourData : public FDabdabaCrowdNodeData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (ClampMin = "0", ClampMax = "23"))
	int32 FromHour = 6;

	/** Exclusive. A range with ToHour below FromHour runs over midnight. */
	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (ClampMin = "0", ClampMax = "24"))
	int32 ToHour = 22;
};

USTRUCT(meta = (DisplayName = "Game Hour In Range", Category = "Dabdaba|Crowd"))
struct DABDABA_API FDabdabaCrowdHourCondition : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FDabdabaCrowdHourData;

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;

	static bool IsHourInRange(int32 Hour, int32 FromHour, int32 ToHour);
};

USTRUCT(meta = (DisplayName = "Needs Rain Shelter", Category = "Dabdaba|Crowd"))
struct DABDABA_API FDabdabaCrowdRainCondition : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FDabdabaCrowdNodeData;

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;
};

USTRUCT(meta = (DisplayName = "Has Threat", Category = "Dabdaba|Crowd"))
struct DABDABA_API FDabdabaCrowdThreatCondition : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FDabdabaCrowdNodeData;

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;
};

USTRUCT()
struct DABDABA_API FDabdabaCrowdRoutineData : public FDabdabaCrowdNodeData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter")
	EDabdabaCrowdRoutine Routine = EDabdabaCrowdRoutine::Commuter;
};

USTRUCT(meta = (DisplayName = "Routine Is", Category = "Dabdaba|Crowd"))
struct DABDABA_API FDabdabaCrowdRoutineCondition : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FDabdabaCrowdRoutineData;

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;
};
