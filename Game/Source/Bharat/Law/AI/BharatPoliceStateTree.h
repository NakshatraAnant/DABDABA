// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "StateTreeConditionBase.h"
#include "StateTreeEvaluatorBase.h"
#include "StateTreeTaskBase.h"

#include "BharatPoliceStateTree.generated.h"

class AAIController;
class ABharatCharacter;
class ABharatPoliceAIController;

/**
 * State Tree nodes for NPC police. They are thin: each one calls a step on ABharatPoliceAIController, so the behaviour
 * is in one place and the tree (docs/manual/WS-F.md) only chooses between steps. Schema: StateTree AI Component, with
 * context actor class Pawn, because one controller drives a jeep first and an officer later.
 */
USTRUCT(meta = (Hidden))
struct BHARAT_API FBharatPoliceTaskBase : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	virtual bool Link(FStateTreeLinker& Linker) override;

protected:
	ABharatPoliceAIController* GetPolice(const FStateTreeExecutionContext& Context) const;

	TStateTreeExternalDataHandle<AAIController> ControllerHandle;
};

/** Walks the beat. Never finishes. */
USTRUCT(meta = (DisplayName = "Police Patrol", Category = "Bharat Police"))
struct BHARAT_API FBharatPolicePatrolTask : public FBharatPoliceTaskBase
{
	GENERATED_BODY()
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
};

/** Goes to where the suspect was last seen. Succeeds there. */
USTRUCT(meta = (DisplayName = "Police Respond", Category = "Bharat Police"))
struct BHARAT_API FBharatPoliceRespondTask : public FBharatPoliceTaskBase
{
	GENERATED_BODY()
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
};

/** Runs after the suspect. Succeeds within arm's reach. */
USTRUCT(meta = (DisplayName = "Police Pursue On Foot", Category = "Bharat Police"))
struct BHARAT_API FBharatPolicePursueFootTask : public FBharatPoliceTaskBase
{
	GENERATED_BODY()
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
};

/** Drives after the suspect and steps out when they stop. Fails when no officer could step out. */
USTRUCT(meta = (DisplayName = "Police Pursue In Vehicle", Category = "Bharat Police"))
struct BHARAT_API FBharatPolicePursueVehicleTask : public FBharatPoliceTaskBase
{
	GENERATED_BODY()
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

/** Cuffs, waits for transport and books. Stands by while a player officer is near. Succeeds when booked. */
USTRUCT(meta = (DisplayName = "Police Arrest", Category = "Bharat Police"))
struct BHARAT_API FBharatPoliceArrestTask : public FBharatPoliceTaskBase
{
	GENERATED_BODY()
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
};

/** Shoots while force is allowed. Succeeds as soon as it is not (hands up, gun away, downed, out of sight). */
USTRUCT(meta = (DisplayName = "Police Engage", Category = "Bharat Police"))
struct BHARAT_API FBharatPoliceEngageTask : public FBharatPoliceTaskBase
{
	GENERATED_BODY()
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

UENUM(BlueprintType)
enum class EBharatPoliceQuestion : uint8
{
	HasSuspect,
	SeesSuspect,
	MayUseForce,
	IsDriving,
	IsSuspectDriving
};

USTRUCT()
struct BHARAT_API FBharatPoliceConditionData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter") EBharatPoliceQuestion Question = EBharatPoliceQuestion::HasSuspect;
	UPROPERTY(EditAnywhere, Category = "Parameter") bool bInvert = false;
};

/** One yes/no fact about the unit. */
USTRUCT(meta = (DisplayName = "Police Question", Category = "Bharat Police"))
struct BHARAT_API FBharatPoliceCondition : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FBharatPoliceConditionData;

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;

	TStateTreeExternalDataHandle<AAIController> ControllerHandle;
};

USTRUCT()
struct BHARAT_API FBharatPoliceLevelConditionData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (ClampMin = 1, ClampMax = 5)) int32 MinFirLevel = 1;
	/** Metres; 0 accepts any distance. */
	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (ClampMin = 0)) float MaxDistanceM = 0.f;
};

/** The suspect's FIR level is high enough and they are near enough. */
USTRUCT(meta = (DisplayName = "Police Suspect Level And Range", Category = "Bharat Police"))
struct BHARAT_API FBharatPoliceLevelCondition : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FBharatPoliceLevelConditionData;

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;

	TStateTreeExternalDataHandle<AAIController> ControllerHandle;
};

USTRUCT()
struct BHARAT_API FBharatPoliceEvaluatorData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Output") TObjectPtr<AActor> Suspect = nullptr;
	UPROPERTY(EditAnywhere, Category = "Output") FVector LastKnownLocation = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, Category = "Output") int32 FirLevel = 0;
	UPROPERTY(EditAnywhere, Category = "Output") float DistanceM = 0.f;
	UPROPERTY(EditAnywhere, Category = "Output") bool bSeesSuspect = false;
};

/** Publishes what the unit knows, for bindings to engine nodes (play animation, look at, voice lines). */
USTRUCT(meta = (DisplayName = "Police Knowledge", Category = "Bharat Police"))
struct BHARAT_API FBharatPoliceEvaluator : public FStateTreeEvaluatorCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FBharatPoliceEvaluatorData;

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual void Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;

	TStateTreeExternalDataHandle<AAIController> ControllerHandle;
};
