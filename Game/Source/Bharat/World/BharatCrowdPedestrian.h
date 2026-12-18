// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "World/BharatTrafficTypes.h"

#include "BharatCrowdPedestrian.generated.h"

class UCapsuleComponent;
class USkeletalMeshComponent;
class UStateTreeComponent;

/**
 * An ambient pedestrian. Locally simulated and pooled by UBharatCrowdSubsystem on each phone; spawned replicated by
 * the server only when promoted (a robbery victim or a witness). It walks the road graph's footpaths towards the goal
 * its routine picks, waits for the walk phase at signalled crossings, shelters from rain and steps away from danger.
 * The routine runs in a State Tree when DA_TrafficVisuals names one, otherwise in the built-in C++ routine that
 * follows the same schedule.
 */
UCLASS()
class BHARAT_API ABharatCrowdPedestrian : public APawn
{
	GENERATED_BODY()

public:
	ABharatCrowdPedestrian();

	virtual void Tick(float DeltaSeconds) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Sets who this pedestrian is and where it stands (pool reuse). */
	void InitAgent(const FBharatTrafficAgentRef& InRef, uint64 InSeed, FIntPoint InTile, int32 InPath, float InDistance);
	void ReleaseAgent();
	bool IsInUse() const { return AgentRef.IsValid(); }

	UFUNCTION(BlueprintPure, Category = "Bharat|Crowd")
	EBharatCrowdRoutine GetRoutine() const { return Routine; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Crowd")
	EBharatCrowdActivity GetActivity() const { return Activity; }

	/** Starts walking towards the goal of an activity (chosen by the crowd subsystem). */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Crowd")
	void BeginActivity(EBharatCrowdActivity NewActivity);

	UFUNCTION(BlueprintCallable, Category = "Bharat|Crowd")
	void StopMoving();

	UFUNCTION(BlueprintPure, Category = "Bharat|Crowd")
	bool HasArrived() const;

	UFUNCTION(BlueprintPure, Category = "Bharat|Crowd")
	bool HasThreat() const { return ThreatSeconds > 0.f; }

	/** Something dangerous happened nearby (a horn, a speeding car, a gunshot): step away from it. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Crowd")
	void NotifyThreat(const FVector& Source, float Seconds);

	UFUNCTION(BlueprintPure, Category = "Bharat|Crowd")
	bool HasUmbrella() const { return bUmbrella; }

	/** Walking speed (cm/s) the animation blueprint reads. */
	UFUNCTION(BlueprintPure, Category = "Bharat|Crowd")
	float GetWalkSpeed() const { return CurrentSpeed; }

	/** Server: struck by a vehicle. The promoted pedestrian goes down for everybody. */
	void KnockDown(const FVector& Impulse);

	UFUNCTION(BlueprintPure, Category = "Bharat|Crowd")
	bool IsKnockedDown() const { return bKnockedDown; }

	const FBharatTrafficAgentRef& GetAgentRef() const { return AgentRef; }

	/** Server: marks this actor as the networked twin of a local agent. */
	void SetPromotedFrom(const FBharatTrafficAgentRef& Ref);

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

	UPROPERTY(VisibleAnywhere, Category = "Bharat|Crowd")
	TObjectPtr<UCapsuleComponent> Capsule;

	UPROPERTY(VisibleAnywhere, Category = "Bharat|Crowd")
	TObjectPtr<USkeletalMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, Category = "Bharat|Crowd")
	TObjectPtr<UStateTreeComponent> StateTree;

	UPROPERTY(ReplicatedUsing = OnRep_PromotedFrom)
	FBharatTrafficAgentRef PromotedFrom;

private:
	void BuiltInRoutineTick(float DeltaSeconds);
	void MoveAlongPaths(float DeltaSeconds);
	void ChooseNextPath();
	void ApplyAppearance(bool bStartBrain);

	FBharatTrafficAgentRef AgentRef;
	uint64 Seed = 0;
	EBharatCrowdRoutine Routine = EBharatCrowdRoutine::Commuter;
	EBharatCrowdActivity Activity = EBharatCrowdActivity::Wander;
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
