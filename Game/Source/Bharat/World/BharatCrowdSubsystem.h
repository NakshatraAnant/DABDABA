// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "World/BharatTrafficTypes.h"

#include "BharatCrowdSubsystem.generated.h"

class ABharatCrowdPedestrian;

/**
 * Ambient pedestrians on each phone: generated per tile from the shared seed and the server clock like traffic,
 * walking the road graph's footpaths with daily routines (commuters at rush hour, joggers at the sea face at dawn,
 * vendors at their spots, everyone under an awning in a downpour). Capped by the graphics tier's GetMaxNpcs.
 */
UCLASS()
class BHARAT_API UBharatCrowdSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Schedule of the daily routines (also the State Tree schema's reference, docs/manual/WS-E.md). */
	static EBharatCrowdActivity ActivityFor(EBharatCrowdRoutine Routine, int32 GameHour, bool bRaining, bool bHasUmbrella);

	/** A goal position for a pedestrian's activity, chosen from footpaths of active tiles with its seed and the hour. */
	FVector ChooseGoal(const ABharatCrowdPedestrian& Pedestrian, EBharatCrowdActivity Activity, uint64 Seed);

	/** True while a signalled crossing shows the walk phase (unsignalled crossings are always open). */
	bool IsCrossingOpen(FIntPoint Tile, int32 FootpathIndex);

	/** Pedestrians near the source step away (horns, gunshots, a car on the footpath). */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Crowd")
	void NotifyDanger(const FVector& Location, float RadiusCm, float Seconds);

	UFUNCTION(BlueprintPure, Category = "Bharat|Crowd")
	int32 GetPedestrianCount() const;

	/** Current game hour (0..23) for routines. */
	int32 GetGameHour() const;

	bool IsRaining() const;

	void SetEnabled(bool bInEnabled);
	void SetViewOverride(const FVector& Location) { ViewOverride = Location; bHasViewOverride = true; }

	/** Hides the local copy of an agent while its promoted twin exists. */
	void SetAgentSuppressed(const FBharatTrafficAgentRef& Ref, bool bSuppressed);

	bool FindNearestPedestrian(const FVector& Location, float RadiusCm, FBharatTrafficAgentRef& OutRef, FTransform& OutTransform) const;

private:
	void UpdateTiles();
	void PopulateTile(const FIntPoint& Tile, int64 Epoch, int32 Count);
	ABharatCrowdPedestrian* AcquirePedestrian();

	struct FActiveTile
	{
		int64 Epoch = 0;
		int32 Count = 0;
	};

	TMap<FIntPoint, FActiveTile> ActiveTiles;
	TSet<FBharatTrafficAgentRef> Suppressed;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ABharatCrowdPedestrian>> Pool;

	float SecondsSinceUpdate = 100.f;
	bool bEnabled = true;
	bool bHasViewOverride = false;
	FVector ViewOverride = FVector::ZeroVector;
};
