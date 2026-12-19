// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "World/DabdabaTrafficTypes.h"

#include "DabdabaCrowdPedestrian.generated.h"

class UCapsuleComponent;
class USkeletalMeshComponent;
class UStateTreeComponent;

/**
 * An ambient pedestrian. Locally simulated and pooled by UDabdabaCrowdSubsystem on each phone; spawned replicated by
 * the server only when promoted (a robbery victim or a witness). It walks the road graph's footpaths towards the goal
 * its routine picks, waits for the walk phase at signalled crossings, shelters from rain and steps away from danger.
 * The routine runs in a State Tree when DA_TrafficVisuals names one, otherwise in the built-in C++ routine that
 * follows the same schedule.
 */
UCLASS()
class DABDABA_API ADabdabaCrowdPedestrian : public APawn
{
	GENERATED_BODY()

public:
	ADabdabaCrowdPedestrian();

	virtual void Tick(float DeltaSeconds) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Sets who this pedestrian is and where it stands (pool reuse). */
	void InitAgent(const FDabdabaTrafficAgentRef& InRef, uint64 InSeed, FIntPoint InTile, int32 InPath, float InDistance);
	void ReleaseAgent();
	bool IsInUse() const { return AgentRef.IsValid(); }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Crowd")
	EDabdabaCrowdRoutine GetRoutine() const { return Routine; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Crowd")
	EDabdabaCrowdActivity GetActivity() const { return Activity; }

	/** Starts walking towards the goal of an activity (chosen by the crowd subsystem). */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Crowd")
	void BeginActivity(EDabdabaCrowdActivity NewActivity);

	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Crowd")
	void StopMoving();

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Crowd")
	bool HasArrived() const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Crowd")
	bool HasThreat() const { return ThreatSeconds > 0.f; }

	/** Something dangerous happened nearby (a horn, a speeding car, a gunshot): step away from it. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Crowd")
	void NotifyThreat(const FVector& Source, float Seconds);

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Crowd")
	bool HasUmbrella() const { return bUmbrella; }

	/** Walking speed (cm/s) the animation blueprint reads. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Crowd")
	float GetWalkSpeed() const { return CurrentSpeed; }

	/** Server: struck by a vehicle. The promoted pedestrian goes down for everybody. */
	void KnockDown(const FVector& Impulse);

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Crowd")
	bool IsKnockedDown() const { return bKnockedDown; }

	const FDabdabaTrafficAgentRef& GetAgentRef() const { return AgentRef; }

	/** Server: marks this actor as the networked twin of a local agent. */
	void SetPromotedFrom(const FDabdabaTrafficAgentRef& Ref);

	/** True when this pedestrian runs a State Tree rather than the built-in routine. */
	bool UsesStateTree() const { return bStateTreeRunning; }

protected:
	UFUNCTION()
	void OnRep_PromotedFrom();

	UFUNCTION()
	void OnRep_KnockedDown();

	UPROPERTY(ReplicatedUsing = OnRep_KnockedDown)
	bool bKnockedDown = false;

	UPROPERTY(Replicated)
	FVector_NetQuantize KnockImpulse = FVector::ZeroVector;

	UPROPERTY(VisibleAnywhere, Category = "Dabdaba|Crowd")
	TObjectPtr<UCapsuleComponent> Capsule;

	UPROPERTY(VisibleAnywhere, Category = "Dabdaba|Crowd")
	TObjectPtr<USkeletalMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, Category = "Dabdaba|Crowd")
	TObjectPtr<UStateTreeComponent> StateTree;

	UPROPERTY(ReplicatedUsing = OnRep_PromotedFrom)
	FDabdabaTrafficAgentRef PromotedFrom;

private:
	void BuiltInRoutineTick(float DeltaSeconds);
	void MoveAlongPaths(float DeltaSeconds);
	void ChooseNextPath();
	void ApplyAppearance(bool bStartBrain);

	FDabdabaTrafficAgentRef AgentRef;
	uint64 Seed = 0;
	EDabdabaCrowdRoutine Routine = EDabdabaCrowdRoutine::Commuter;
	EDabdabaCrowdActivity Activity = EDabdabaCrowdActivity::Wander;
	FIntPoint PathTile = FIntPoint::ZeroValue;
	int32 PathIndex = INDEX_NONE;
	float PathDistance = 0.f;
	float PathDirection = 1.f;
	FVector Goal = FVector::ZeroVector;
	bool bMoving = false;
	bool bUmbrella = false;
	bool bStateTreeRunning = false;
	float CurrentSpeed = 0.f;
	float WalkSpeed = 130.f;
	float ThreatSeconds = 0.f;
	FVector ThreatSource = FVector::ZeroVector;
	float RoutineCheckSeconds = 0.f;
	int32 PathChanges = 0;
};
