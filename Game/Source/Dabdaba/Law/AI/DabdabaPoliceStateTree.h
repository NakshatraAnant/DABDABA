// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "StateTreeConditionBase.h"
#include "StateTreeEvaluatorBase.h"
#include "StateTreeTaskBase.h"

#include "DabdabaPoliceStateTree.generated.h"

class AAIController;
class ADabdabaCharacter;
class ADabdabaPoliceAIController;

/**
 * State Tree nodes for NPC police. They are thin: each one calls a step on ADabdabaPoliceAIController, so the behaviour
 * is in one place and the tree (docs/manual/WS-F.md) only chooses between steps. Schema: StateTree AI Component, with
 * context actor class Pawn, because one controller drives a jeep first and an officer later.
 */
USTRUCT(meta = (Hidden))
struct DABDABA_API FDabdabaPoliceTaskBase : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	virtual bool Link(FStateTreeLinker& Linker) override;

protected:
	ADabdabaPoliceAIController* GetPolice(const FStateTreeExecutionContext& Context) const;

	TStateTreeExternalDataHandle<AAIController> ControllerHandle;
};

/** Walks the beat. Never finishes. */
USTRUCT(meta = (DisplayName = "Police Patrol", Category = "Dabdaba Police"))
struct DABDABA_API FDabdabaPolicePatrolTask : public FDabdabaPoliceTaskBase
{
	GENERATED_BODY()
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
};

/** Goes to where the suspect was last seen. Succeeds there. */
USTRUCT(meta = (DisplayName = "Police Respond", Category = "Dabdaba Police"))
struct DABDABA_API FDabdabaPoliceRespondTask : public FDabdabaPoliceTaskBase
{
	GENERATED_BODY()
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
};

/** Runs after the suspect. Succeeds within arm's reach. */
USTRUCT(meta = (DisplayName = "Police Pursue On Foot", Category = "Dabdaba Police"))
struct DABDABA_API FDabdabaPolicePursueFootTask : public FDabdabaPoliceTaskBase
{
	GENERATED_BODY()
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
};

/** Drives after the suspect and steps out when they stop. Fails when no officer could step out. */
USTRUCT(meta = (DisplayName = "Police Pursue In Vehicle", Category = "Dabdaba Police"))
struct DABDABA_API FDabdabaPolicePursueVehicleTask : public FDabdabaPoliceTaskBase
{
	GENERATED_BODY()
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

/** Cuffs, waits for transport and books. Stands by while a player officer is near. Succeeds when booked. */
USTRUCT(meta = (DisplayName = "Police Arrest", Category = "Dabdaba Police"))
struct DABDABA_API FDabdabaPoliceArrestTask : public FDabdabaPoliceTaskBase
{
	GENERATED_BODY()
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
};

/** Shoots while force is allowed. Succeeds as soon as it is not (hands up, gun away, downed, out of sight). */
USTRUCT(meta = (DisplayName = "Police Engage", Category = "Dabdaba Police"))
struct DABDABA_API FDabdabaPoliceEngageTask : public FDabdabaPoliceTaskBase
{
	GENERATED_BODY()
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

UENUM(BlueprintType)
enum class EDabdabaPoliceQuestion : uint8
{
	HasSuspect,
	SeesSuspect,
	MayUseForce,
	IsDriving,
	IsSuspectDriving
};

USTRUCT()
struct DABDABA_API FDabdabaPoliceConditionData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter") EDabdabaPoliceQuestion Question = EDabdabaPoliceQuestion::HasSuspect;
	UPROPERTY(EditAnywhere, Category = "Parameter") bool bInvert = false;
};

/** One yes/no fact about the unit. */
USTRUCT(meta = (DisplayName = "Police Question", Category = "Dabdaba Police"))
struct DABDABA_API FDabdabaPoliceCondition : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDabdabaPoliceConditionData;

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;

	TStateTreeExternalDataHandle<AAIController> ControllerHandle;
};

USTRUCT()
struct DABDABA_API FDabdabaPoliceLevelConditionData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (ClampMin = 1, ClampMax = 5)) int32 MinFirLevel = 1;
	/** Metres; 0 accepts any distance. */
	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (ClampMin = 0)) float MaxDistanceM = 0.f;
};

/** The suspect's FIR level is high enough and they are near enough. */
USTRUCT(meta = (DisplayName = "Police Suspect Level And Range", Category = "Dabdaba Police"))
struct DABDABA_API FDabdabaPoliceLevelCondition : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDabdabaPoliceLevelConditionData;

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;

	TStateTreeExternalDataHandle<AAIController> ControllerHandle;
};

USTRUCT()
struct DABDABA_API FDabdabaPoliceEvaluatorData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Output") TObjectPtr<AActor> Suspect = nullptr;
	UPROPERTY(EditAnywhere, Category = "Output") FVector LastKnownLocation = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, Category = "Output") int32 FirLevel = 0;
	UPROPERTY(EditAnywhere, Category = "Output") float DistanceM = 0.f;
	UPROPERTY(EditAnywhere, Category = "Output") bool bSeesSuspect = false;
};

/** Publishes what the unit knows, for bindings to engine nodes (play animation, look at, voice lines). */
USTRUCT(meta = (DisplayName = "Police Knowledge", Category = "Dabdaba Police"))
struct DABDABA_API FDabdabaPoliceEvaluator : public FStateTreeEvaluatorCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDabdabaPoliceEvaluatorData;

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual void Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;

	TStateTreeExternalDataHandle<AAIController> ControllerHandle;
};
