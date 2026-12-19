// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/DabdabaTypes.h"
#include "GameFramework/Volume.h"
#include "Subsystems/WorldSubsystem.h"

#include "DabdabaZoneSubsystem.generated.h"

struct FDabdabaTrafficZoneRow;

/**
 * A zone of the Mumbai slice placed in the level (the map import script creates one per zone from zones.json).
 * Overlaps the DabdabaZoneVolume profile only, so it never blocks anything.
 */
UCLASS()
class DABDABA_API ADabdabaZoneVolume : public AVolume
{
	GENERATED_BODY()

public:
	ADabdabaZoneVolume();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|Zone")
	EDabdabaZone Zone = EDabdabaZone::None;

	/** Higher wins where volumes overlap (a plaza inside a larger zone). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|Zone")
	int32 Priority = 0;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FDabdabaZoneChanged, EDabdabaZone, OldZone, EDabdabaZone, NewZone);

/**
 * Which zone a point is in (Terminus Square, Bazaar Lanes, ...). Placed volumes come first; zones.json polygons are the
 * fallback, so traffic law speed limits work even in a level without volumes. Zone traffic data (speed limit,
 * density, flooding) is in traffic.json zone_traffic.
 */
UCLASS()
class DABDABA_API UDabdabaZoneSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Zone")
	EDabdabaZone GetZoneAt(const FVector& Location) const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Zone")
	FText GetZoneDisplayName(EDabdabaZone Zone) const;

	/** Speed limit (km/h) for traffic law: the zone's limit, or the default city limit outside any zone. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Zone")
	float GetSpeedLimitKmh(EDabdabaZone Zone) const;

	/** zone_traffic row for a zone, or null. */
	const FDabdabaTrafficZoneRow* GetTrafficRow(EDabdabaZone Zone) const;

	/** Tracks the zone of the local player's view for the HUD ("Bazaar Lanes" top-left); fires OnLocalZoneChanged. */
	void UpdateLocalZone(const FVector& ViewLocation);

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Zone")
	EDabdabaZone GetLocalZone() const { return LocalZone; }

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Zone")
	FDabdabaZoneChanged OnLocalZoneChanged;

	void RegisterVolume(ADabdabaZoneVolume* Volume);
	void UnregisterVolume(ADabdabaZoneVolume* Volume);

	/** Rebuilds polygons from the Zones table (also after a content reload). */
	void LoadPolygons();

	/** Adds a polygon directly (tests, debug). Points in world cm. */
	void AddPolygon(EDabdabaZone Zone, const TArray<FVector2D>& PointsCm);

private:
	struct FZonePolygon
	{
		EDabdabaZone Zone = EDabdabaZone::None;
		TArray<FVector2D> Points;
		FBox2D Bounds = FBox2D(ForceInit);
	};

	static bool PolygonContains(const TArray<FVector2D>& Points, const FVector2D& Point);

	TArray<TWeakObjectPtr<ADabdabaZoneVolume>> Volumes;
	TArray<FZonePolygon> Polygons;
	TMap<EDabdabaZone, FText> DisplayNames;
	EDabdabaZone LocalZone = EDabdabaZone::None;
};
