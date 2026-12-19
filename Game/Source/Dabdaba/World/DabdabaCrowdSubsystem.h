// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "World/DabdabaTrafficTypes.h"

#include "DabdabaCrowdSubsystem.generated.h"

class ADabdabaCrowdPedestrian;

/**
 * Ambient pedestrians on each phone: generated per tile from the shared seed and the server clock like traffic,
 * walking the road graph's footpaths with daily routines (commuters at rush hour, joggers at the sea face at dawn,
 * vendors at their spots, everyone under an awning in a downpour). Capped by the graphics tier's GetMaxNpcs.
 */
UCLASS()
class DABDABA_API UDabdabaCrowdSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Schedule of the daily routines (also the State Tree schema's reference, docs/manual/WS-E.md). */
	static EDabdabaCrowdActivity ActivityFor(EDabdabaCrowdRoutine Routine, int32 GameHour, bool bRaining, bool bHasUmbrella);

	/** A goal position for a pedestrian's activity, chosen from footpaths of active tiles with its seed and the hour. */
	FVector ChooseGoal(const ADabdabaCrowdPedestrian& Pedestrian, EDabdabaCrowdActivity Activity, uint64 Seed);

	/** True while a signalled crossing shows the walk phase (unsignalled crossings are always open). */
	bool IsCrossingOpen(FIntPoint Tile, int32 FootpathIndex);

	/** Pedestrians near the source step away (horns, gunshots, a car on the footpath). */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Crowd")
	void NotifyDanger(const FVector& Location, float RadiusCm, float Seconds);

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Crowd")
	int32 GetPedestrianCount() const;

	/** Current game hour (0..23) for routines. */
	int32 GetGameHour() const;

	bool IsRaining() const;

	void SetEnabled(bool bInEnabled);
	void SetViewOverride(const FVector& Location) { ViewOverride = Location; bHasViewOverride = true; }

	/** Hides the local copy of an agent while its promoted twin exists. */
	void SetAgentSuppressed(const FDabdabaTrafficAgentRef& Ref, bool bSuppressed);

	bool FindNearestPedestrian(const FVector& Location, float RadiusCm, FDabdabaTrafficAgentRef& OutRef, FTransform& OutTransform) const;

private:
	void UpdateTiles();
	void PopulateTile(const FIntPoint& Tile, int64 Epoch, int32 Count);
	ADabdabaCrowdPedestrian* AcquirePedestrian();

	struct FActiveTile
	{
		int64 Epoch = 0;
		int32 Count = 0;
	};

	TMap<FIntPoint, FActiveTile> ActiveTiles;
	TSet<FDabdabaTrafficAgentRef> Suppressed;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ADabdabaCrowdPedestrian>> Pool;

	float SecondsSinceUpdate = 100.f;
	bool bEnabled = true;
	bool bHasViewOverride = false;
	FVector ViewOverride = FVector::ZeroVector;
};
