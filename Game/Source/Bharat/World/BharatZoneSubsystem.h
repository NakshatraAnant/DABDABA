// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/BharatTypes.h"
#include "GameFramework/Volume.h"
#include "Subsystems/WorldSubsystem.h"

#include "BharatZoneSubsystem.generated.h"

struct FBharatTrafficZoneRow;

/**
 * A zone of the Mumbai slice placed in the level (the map import script creates one per zone from zones.json).
 * Overlaps the BharatZoneVolume profile only, so it never blocks anything.
 */
UCLASS()
class BHARAT_API ABharatZoneVolume : public AVolume
{
	GENERATED_BODY()

public:
	ABharatZoneVolume();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bharat|Zone")
	EBharatZone Zone = EBharatZone::None;

	/** Higher wins where volumes overlap (a plaza inside a larger zone). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bharat|Zone")
	int32 Priority = 0;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBharatZoneChanged, EBharatZone, OldZone, EBharatZone, NewZone);

/**
 * Which zone a point is in (Terminus Square, Bazaar Lanes, ...). Placed volumes come first; zones.json polygons are the
 * fallback, so traffic law speed limits work even in a level without volumes. Zone traffic data (speed limit,
 * density, flooding) is in traffic.json zone_traffic.
 */
UCLASS()
class BHARAT_API UBharatZoneSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	UFUNCTION(BlueprintPure, Category = "Bharat|Zone")
	EBharatZone GetZoneAt(const FVector& Location) const;

	UFUNCTION(BlueprintPure, Category = "Bharat|Zone")
	FText GetZoneDisplayName(EBharatZone Zone) const;

	/** Speed limit (km/h) for traffic law: the zone's limit, or the default city limit outside any zone. */
	UFUNCTION(BlueprintPure, Category = "Bharat|Zone")
	float GetSpeedLimitKmh(EBharatZone Zone) const;

	/** zone_traffic row for a zone, or null. */
	const FBharatTrafficZoneRow* GetTrafficRow(EBharatZone Zone) const;

	/** Tracks the zone of the local player's view for the HUD ("Bazaar Lanes" top-left); fires OnLocalZoneChanged. */
	void UpdateLocalZone(const FVector& ViewLocation);

	UFUNCTION(BlueprintPure, Category = "Bharat|Zone")
	EBharatZone GetLocalZone() const { return LocalZone; }

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Zone")
	FBharatZoneChanged OnLocalZoneChanged;

	void RegisterVolume(ABharatZoneVolume* Volume);
	void UnregisterVolume(ABharatZoneVolume* Volume);

	/** Rebuilds polygons from the Zones table (also after a content reload). */
	void LoadPolygons();

	/** Adds a polygon directly (tests, debug). Points in world cm. */
	void AddPolygon(EBharatZone Zone, const TArray<FVector2D>& PointsCm);

private:
	struct FZonePolygon
	{
		EBharatZone Zone = EBharatZone::None;
		TArray<FVector2D> Points;
		FBox2D Bounds = FBox2D(ForceInit);
	};

	static bool PolygonContains(const TArray<FVector2D>& Points, const FVector2D& Point);

	TArray<TWeakObjectPtr<ABharatZoneVolume>> Volumes;
	TArray<FZonePolygon> Polygons;
	TMap<EBharatZone, FText> DisplayNames;
	EBharatZone LocalZone = EBharatZone::None;
};
