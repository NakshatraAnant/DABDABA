// Copyright DABDABA. All rights reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "Vehicles/DabdabaVehicleTypes.h"

#include "DabdabaTwoWheelerComponent.generated.h"

class ADabdabaVehiclePawn;

/**
 * Keeps a two-wheeler up the way a rider does: it leans into the corner that the speed and steering ask for, with a
 * moment of counter-steer first, wobbles more with a heavy pillion, and stands on the rider's feet when slow. When the
 * tyres cannot hold the lean, or a crash knocks it over, it falls and throws the riders (docs/01_Game_design.md).
 * Runs wherever the physics runs: the server and the driving player's phone.
 */
UCLASS(ClassGroup = (Dabdaba))
class DABDABA_API UDabdabaTwoWheelerComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDabdabaTwoWheelerComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	void Configure(const FDabdabaVehicleRow& Row, const FDabdabaVehiclePhysicsRow& Physics);

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Vehicle")
	bool IsFallen() const { return bFallen; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Vehicle")
	float GetLeanDegrees() const;

	/** Steering bias from balancing, added to the rider's input (-1..1): the counter-steer. */
	float GetSteerBias() const { return SteerBias; }

	/** True while a foot is on the road (animation). */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Vehicle")
	bool IsFootDown() const;

	/** Server: the bike goes down at this speed; riders come off and are hurt. */
	void Fall(float SpeedKmh);

	/** Server: somebody picks the bike up. */
	void StandUp();

private:
	UFUNCTION()
	void OnRep_Fallen();

	ADabdabaVehiclePawn* GetVehicle() const;

	UPROPERTY(ReplicatedUsing = OnRep_Fallen)
	bool bFallen = false;

	bool bActive = false;
	float KerbMassKg = 110.f;
	float UprightStrength = 1.f;
	float CogHeightM = 0.55f;
	float SteerBias = 0.f;
	float LeanPhase = 0.f;
	float LastTargetLean = 0.f;
	float SecondsBeyondGrip = 0.f;
};
