// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Rules/TrafficRules.h"
#include "Subsystems/WorldSubsystem.h"
#include "World/DabdabaRoadGraph.h"

#include "DabdabaRoadGraphSubsystem.generated.h"

UENUM(BlueprintType)
enum class EDabdabaSignalLight : uint8
{
	Green,
	Amber,
	Red
};

/** A lane found near a position. */
struct DABDABA_API FDabdabaLaneHit
{
	FIntPoint Tile = FIntPoint::ZeroValue;
	int32 LaneIndex = INDEX_NONE;
	float DistanceAlong = 0.f;
	FVector Direction = FVector::ForwardVector;
	float LateralDistanceCm = 0.f;
	const FDabdabaRoadLane* Lane = nullptr;

	bool IsValid() const { return Lane != nullptr; }
};

/**
 * Road graph tiles for the current map, loaded on demand and cached, plus the signal clock. Exists on clients and
 * servers: clients drive ambient traffic and crowds with it, the server checks red-signal jumps, wrong-way driving and
 * no-parking with the same data, so a camera challan always matches the light the player saw.
 */
UCLASS()
class DABDABA_API UDabdabaRoadGraphSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Replaces the tile source (tests, tools). Clears the cache. */
	void SetLoader(TSharedPtr<IDabdabaRoadGraphLoader> InLoader);

	/** The tile, loading it on first use; an empty tile when the map has no roads there. Never null. */
	const FDabdabaRoadTile& GetTile(const FIntPoint& Coord);

	/** Tile coordinate of a world position. */
	FIntPoint TileAt(const FVector& WorldCm) const;

	/** Size of a tile in cm (TrafficSettings.tile_size_m). */
	float GetTileSizeCm() const;

	/** Nearest lane within MaxDistanceCm in this tile and its neighbours. */
	FDabdabaLaneHit FindNearestLane(const FVector& WorldCm, float MaxDistanceCm);

	/** True when the position is inside a no-parking area of the road graph. */
	bool IsNoParking(const FVector& WorldCm);

	/**
	 * Server time in seconds with sub-second precision, from the replicated server clock (Core time subsystem). Signal
	 * phases use it so every phone shows the same light.
	 */
	double GetServerSecondsPrecise() const;

	/** Light of one approach group of a signal at a server time. Uses the "_rush" plan during rush hours. */
	dabdaba::rules::FSignalState GetSignalState(const FDabdabaRoadSignal& Signal, int32 Group, double ServerSeconds) const;

	/** Same as above at the current server time, for Blueprints (signal heads, minimap). */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Traffic")
	EDabdabaSignalLight GetSignalLight(FIntPoint Tile, const FString& SignalId, int32 Group, float& OutSecondsRemaining);

	/** Converts the rules enum. */
	static EDabdabaSignalLight ToLight(dabdaba::rules::ESignalLight Light);

	/** Folder the default loader reads: Content/Data/Roads/<map short name>. */
	FString GetDefaultRoadsDirectory() const;

	int32 GetCachedTileCount() const { return Tiles.Num(); }

private:
	void TrimCache();

	TSharedPtr<IDabdabaRoadGraphLoader> Loader;
	TMap<FIntPoint, TSharedPtr<FDabdabaRoadTile>> Tiles;
	TArray<FIntPoint> UseOrder;
	TSet<FIntPoint> ReportedErrors;
	static constexpr int32 MaxCachedTiles = 64;
};
