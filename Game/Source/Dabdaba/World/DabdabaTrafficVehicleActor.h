// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/DabdabaTrafficTypes.h"

#include "DabdabaTrafficVehicleActor.generated.h"

class UStaticMeshComponent;

/**
 * Visual of one ambient car on this phone. Pooled and moved kinematically by UDabdabaTrafficSubsystem; never
 * replicated. It blocks vehicles and pawns so a player can crash into it, and reports that crash so the NPC can be
 * promoted to a networked vehicle on the server.
 */
UCLASS(NotBlueprintable)
class DABDABA_API ADabdabaTrafficVehicleActor : public AActor
{
	GENERATED_BODY()

public:
	ADabdabaTrafficVehicleActor();

	/** Shows this actor as the given agent's vehicle; loads the mesh for the row on first use. */
	void AssignAgent(const FDabdabaTrafficAgentRef& InRef, FName VehicleRow, bool bTwoWheeler);

	/** Hides the actor and returns it to the pool. */
	void Release();

	bool IsInUse() const { return AgentRef.IsValid(); }
	const FDabdabaTrafficAgentRef& GetAgentRef() const { return AgentRef; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Traffic")
	FName GetVehicleRow() const { return VehicleRow; }

	/** Approximate size (cm) per class for the placeholder box and for following distances. */
	static FVector PlaceholderSize(FName VehicleRow, bool bTwoWheeler);

protected:
	UFUNCTION()
	void HandleHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);

	UPROPERTY(VisibleAnywhere, Category = "Dabdaba|Traffic")
	TObjectPtr<UStaticMeshComponent> Body;

private:
	FDabdabaTrafficAgentRef AgentRef;
	FName VehicleRow;
	double LastHitReportSeconds = -100.0;
};
