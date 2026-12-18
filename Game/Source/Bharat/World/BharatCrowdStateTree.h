// Copyright [Working title]. All rights reserved.
//
// State Tree nodes for pedestrian routines (schema and tree layout in docs/manual/WS-E.md). Every node takes the
// pedestrian from the tree's context actor. The C++ routine in ABharatCrowdPedestrian follows the same schedule.

#pragma once

#include "CoreMinimal.h"
#include "StateTreeConditionBase.h"
#include "StateTreeTaskBase.h"
#include "World/BharatTrafficTypes.h"

#include "BharatCrowdStateTree.generated.h"

class ABharatCrowdPedestrian;

USTRUCT()
struct BHARAT_API FBharatCrowdNodeData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Context")
	TObjectPtr<ABharatCrowdPedestrian> Pedestrian = nullptr;
};

// ------------------------------------------------------------------------------------------------- tasks

USTRUCT()
struct BHARAT_API FBharatCrowdWalkData : public FBharatCrowdNodeData
{
	GENERATED_BODY()

	/** Use the routine's own schedule; otherwise walk for Activity. */
	UPROPERTY(EditAnywhere, Category = "Parameter")
	bool bFollowSchedule = true;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	EBharatCrowdActivity Activity = EBharatCrowdActivity::Wander;
};

/** Walks to the place the routine wants to be. Succeeds on arrival. */
USTRUCT(meta = (DisplayName = "Walk To Routine Goal", Category = "Bharat|Crowd"))
struct BHARAT_API FBharatCrowdWalkTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FBharatCrowdWalkData;

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

USTRUCT()
struct BHARAT_API FBharatCrowdIdleData : public FBharatCrowdNodeData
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
USTRUCT(meta = (DisplayName = "Idle", Category = "Bharat|Crowd"))
struct BHARAT_API FBharatCrowdIdleTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FBharatCrowdIdleData;

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
};

/** Goes to the nearest footpath shelter and stays there until it stops raining. */
USTRUCT(meta = (DisplayName = "Seek Shelter", Category = "Bharat|Crowd"))
struct BHARAT_API FBharatCrowdShelterTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FBharatCrowdNodeData;

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
};

/** Runs from the last threat until it has passed. */
USTRUCT(meta = (DisplayName = "Flee", Category = "Bharat|Crowd"))
struct BHARAT_API FBharatCrowdFleeTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FBharatCrowdNodeData;

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
};

// ------------------------------------------------------------------------------------------------- conditions

USTRUCT()
struct BHARAT_API FBharatCrowdHourData : public FBharatCrowdNodeData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (ClampMin = "0", ClampMax = "23"))
	int32 FromHour = 6;

	/** Exclusive. A range with ToHour below FromHour runs over midnight. */
	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (ClampMin = "0", ClampMax = "24"))
	int32 ToHour = 22;
};

USTRUCT(meta = (DisplayName = "Game Hour In Range", Category = "Bharat|Crowd"))
struct BHARAT_API FBharatCrowdHourCondition : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FBharatCrowdHourData;

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;

	static bool IsHourInRange(int32 Hour, int32 FromHour, int32 ToHour);
};

USTRUCT(meta = (DisplayName = "Needs Rain Shelter", Category = "Bharat|Crowd"))
struct BHARAT_API FBharatCrowdRainCondition : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FBharatCrowdNodeData;

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;
};

USTRUCT(meta = (DisplayName = "Has Threat", Category = "Bharat|Crowd"))
struct BHARAT_API FBharatCrowdThreatCondition : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FBharatCrowdNodeData;

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;
};

USTRUCT()
struct BHARAT_API FBharatCrowdRoutineData : public FBharatCrowdNodeData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter")
	EBharatCrowdRoutine Routine = EBharatCrowdRoutine::Commuter;
};

USTRUCT(meta = (DisplayName = "Routine Is", Category = "Bharat|Crowd"))
struct BHARAT_API FBharatCrowdRoutineCondition : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FBharatCrowdRoutineData;

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;
};
