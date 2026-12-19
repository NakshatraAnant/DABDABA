// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/DabdabaRoadGraphSubsystem.h"

#include "DabdabaTrafficSignalActor.generated.h"

class UStaticMeshComponent;

/**
 * A signal head: shows the light its approach has at the server's time, the same on every phone with no replication.
 * The mesh's material needs scalar parameters "Red", "Amber", "Green" and "Walk" (0 or 1).
 */
UCLASS()
class DABDABA_API ADabdabaTrafficSignalActor : public AActor
{
	GENERATED_BODY()

public:
	ADabdabaTrafficSignalActor();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Signal id of the road-graph tile this actor stands in ("sig_<junction>"). Empty takes the nearest signal. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|Traffic")
	FString SignalId;

	/** Which approach it faces. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|Traffic")
	int32 Group = 0;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Traffic")
	EDabdabaSignalLight GetLight() const { return Light; }

	/** Whole seconds left on this light, for the countdown board. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Traffic")
	int32 GetCountdown() const { return Countdown; }

private:
	UPROPERTY(VisibleAnywhere, Category = "Dabdaba|Traffic")
	TObjectPtr<UStaticMeshComponent> Mesh;

	EDabdabaSignalLight Light = EDabdabaSignalLight::Red;
	bool bWalk = false;
	bool bShown = false;
	int32 Countdown = 0;
};
