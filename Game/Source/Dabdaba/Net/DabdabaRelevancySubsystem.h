// Copyright Dabdaba project. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "DabdabaRelevancySubsystem.generated.h"

/**
 * Server: sets how far each replicated actor is sent. Players and vehicles 250 m, small objects 80 m; everything else
 * keeps its class default. Runs before an actor starts replicating, so the Iris grid filter sees the right distance.
 */
UCLASS()
class DABDABA_API UDabdabaRelevancySubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/** Distance in cm for an actor, or 0 when the class default applies. */
	static float GetRelevancyDistance(const AActor* Actor);

	/** Applies the distance to one actor (called automatically for spawned and level actors). */
	static void ApplyRelevancy(AActor* Actor);

private:
	FDelegateHandle PreSpawnHandle;
};
