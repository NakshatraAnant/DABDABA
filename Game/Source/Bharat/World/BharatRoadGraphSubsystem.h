// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Rules/TrafficRules.h"
#include "Subsystems/WorldSubsystem.h"
#include "World/BharatRoadGraph.h"

#include "BharatRoadGraphSubsystem.generated.h"

UENUM(BlueprintType)
enum class EBharatSignalLight : uint8
{
	Green,
	Amber,
	Red
};

/** A lane found near a position. */
struct BHARAT_API FBharatLaneHit
{
	FIntPoint Tile = FIntPoint::ZeroValue;
	int32 LaneIndex = INDEX_NONE;
	float DistanceAlong = 0.f;
	FVector Direction = FVector::ForwardVector;
	float LateralDistanceCm = 0.f;
	const FBharatRoadLane* Lane = nullptr;

	bool IsValid() const { return Lane != nullptr; }
};

/**
 * Road graph tiles for the current map, loaded on demand and cached, plus the signal clock. Exists on clients and
 * servers: clients drive ambient traffic and crowds with it, the server checks red-signal jumps, wrong-way driving and
 * no-parking with the same data, so a camera challan always matches the light the player saw.
 */
UCLASS()
class BHARAT_API UBharatRoadGraphSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Replaces the tile source (tests, tools). Clears the cache. */
	void SetLoader(TSharedPtr<IBharatRoadGraphLoader> InLoader);

	/** The tile, loading it on first use; an empty tile when the map has no roads there. Never null. */
	const FBharatRoadTile& GetTile(const FIntPoint& Coord);

	/** Tile coordinate of a world position. */
	FIntPoint TileAt(const FVector& WorldCm) const;

	/** Size of a tile in cm (TrafficSettings.tile_size_m). */
	float GetTileSizeCm() const;

	/** Nearest lane within MaxDistanceCm in this tile and its neighbours. */
	FBharatLaneHit FindNearestLane(const FVector& WorldCm, float MaxDistanceCm);

	/** True when the position is inside a no-parking area of the road graph. */
	bool IsNoParking(const FVector& WorldCm);

	/**
	 * Server time in seconds with sub-second precision, from the replicated server clock (Core time subsystem). Signal
	 * phases use it so every phone shows the same light.
	 */
	double GetServerSecondsPrecise() const;

	/** Light of one approach group of a signal at a server time. Uses the "_rush" plan during rush hours. */
	bharat::rules::FSignalState GetSignalState(const FBharatRoadSignal& Signal, int32 Group, double ServerSeconds) const;

	/** Same as above at the current server time, for Blueprints (signal heads, minimap). */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Traffic")
	EBharatSignalLight GetSignalLight(FIntPoint Tile, const FString& SignalId, int32 Group, float& OutSecondsRemaining);

	/** Converts the rules enum. */
	static EBharatSignalLight ToLight(bharat::rules::ESignalLight Light);

	/** Folder the default loader reads: Content/Data/Roads/<map short name>. */
	FString GetDefaultRoadsDirectory() const;

	int32 GetCachedTileCount() const { return Tiles.Num(); }

private:
	void TrimCache();

	TSharedPtr<IBharatRoadGraphLoader> Loader;
	TMap<FIntPoint, TSharedPtr<FBharatRoadTile>> Tiles;
	TArray<FIntPoint> UseOrder;
	TSet<FIntPoint> ReportedErrors;
	static constexpr int32 MaxCachedTiles = 64;
};
