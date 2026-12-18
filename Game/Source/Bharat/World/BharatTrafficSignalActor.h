// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/BharatRoadGraphSubsystem.h"

#include "BharatTrafficSignalActor.generated.h"

class UStaticMeshComponent;

/**
 * A signal head: shows the light its approach has at the server's time, the same on every phone with no replication.
 * The mesh's material needs scalar parameters "Red", "Amber", "Green" and "Walk" (0 or 1).
 */
UCLASS()
class BHARAT_API ABharatTrafficSignalActor : public AActor
{
	GENERATED_BODY()

public:
	ABharatTrafficSignalActor();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Signal id of the road-graph tile this actor stands in ("sig_<junction>"). Empty takes the nearest signal. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bharat|Traffic")
	FString SignalId;

	/** Which approach it faces. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bharat|Traffic")
	int32 Group = 0;

	UFUNCTION(BlueprintPure, Category = "Bharat|Traffic")
	EBharatSignalLight GetLight() const { return Light; }

	/** Whole seconds left on this light, for the countdown board. */
	UFUNCTION(BlueprintPure, Category = "Bharat|Traffic")
	int32 GetCountdown() const { return Countdown; }

private:
	UPROPERTY(VisibleAnywhere, Category = "Bharat|Traffic")
	TObjectPtr<UStaticMeshComponent> Mesh;

	EBharatSignalLight Light = EBharatSignalLight::Red;
	bool bWalk = false;
	bool bShown = false;
	int32 Countdown = 0;
};
