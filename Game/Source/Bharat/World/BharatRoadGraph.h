// Copyright [Working title]. All rights reserved.
//
// Road graph of one 256 m map tile, as exported by Tools/MapPipeline (schema "bharat.roadgraph/1", documented in
// docs/manual/WS-E.md). Lanes, junction signals with stop lines, footpaths and no-parking areas. Used by the
// client-local traffic and crowd simulations and by the server's traffic law checks, so both read the same map.

#pragma once

#include "CoreMinimal.h"

/** One stop line of a signalised junction: where the lane's traffic must stop on red. */
struct BHARAT_API FBharatStopLine
{
	int32 LaneIndex = INDEX_NONE;
	/** Approach group of the signal plan this lane follows. */
	int32 Group = 0;
	/** Distance along the lane (cm) at which the line lies. */
	float DistanceAlongLane = 0.f;
	FVector Position = FVector::ZeroVector;
};

struct BHARAT_API FBharatRoadSignal
{
	FString Id;
	FString JunctionId;
	/** Signal plan id in TrafficSignalPlans ("two_phase", ...). */
	FName Plan;
	/** Cycle offset in seconds; INDEX_NONE means derive one from the junction id (bharat::rules::DefaultSignalOffset). */
	int32 OffsetSeconds = INDEX_NONE;
	FVector Position = FVector::ZeroVector;
	TArray<FBharatStopLine> StopLines;
};

/** A polyline with cumulative lengths for fast distance-to-point queries. Positions are world cm. */
struct BHARAT_API FBharatPolyline
{
	TArray<FVector> Points;
	TArray<float> Cumulative;

	void Build();
	float Length() const { return Cumulative.Num() > 0 ? Cumulative.Last() : 0.f; }
	/** Point and unit direction at a distance along the line (clamped). */
	void Sample(float Distance, FVector& OutPosition, FVector& OutDirection) const;
	/** Closest point on the line: returns the squared 2D distance and fills the distance along and direction there. */
	double Closest(const FVector& Position, float& OutDistanceAlong, FVector& OutDirection) const;
};

struct BHARAT_API FBharatRoadLane
{
	FString Id;
	FBharatPolyline Line;
	float SpeedLimitKmh = 0.f;
	bool bOneWay = false;
	float WidthM = 3.2f;
	FName Surface = TEXT("tar");
	bool bLowLying = false;
	/** Index of the signal in the tile's Signals, or INDEX_NONE. */
	int32 SignalIndex = INDEX_NONE;
	int32 SignalGroup = 0;
	/** Distance along the lane of its stop line, or a negative value when the lane has none. */
	float StopLineDistance = -1.f;
	/** Indices of lanes in the same tile that continue from this lane's end. */
	TArray<int32> Next;
};

struct BHARAT_API FBharatFootpath
{
	FString Id;
	FBharatPolyline Line;
	float WidthM = 2.f;
	/** Signal whose pedestrian phase controls a crossing on this path, or INDEX_NONE. */
	int32 CrossingSignalIndex = INDEX_NONE;
	/** True for a road crossing segment (zebra); pedestrians wait for the walk phase or a gap. */
	bool bCrossing = false;
};

struct BHARAT_API FBharatNoParkingArea
{
	FString Id;
	/** Polygon in world cm (X, Y). */
	TArray<FVector2D> Polygon;

	bool Contains(const FVector& Position) const;
};

struct BHARAT_API FBharatRoadTile
{
	FIntPoint Coord = FIntPoint::ZeroValue;
	TArray<FBharatRoadLane> Lanes;
	TArray<FBharatRoadSignal> Signals;
	TArray<FBharatFootpath> Footpaths;
	TArray<FBharatNoParkingArea> NoParking;
	float TotalLaneLengthCm = 0.f;
	float TotalFootpathLengthCm = 0.f;

	bool IsEmpty() const { return Lanes.Num() == 0 && Footpaths.Num() == 0; }
};

/** Parses the per-tile JSON export. Pure: no world, no file system (so automation tests feed it text). */
struct BHARAT_API FBharatRoadGraphJson
{
	static constexpr const TCHAR* SchemaId = TEXT("bharat.roadgraph/1");
	static bool ParseTile(const FString& JsonText, FBharatRoadTile& OutTile, FString& OutError);
};

/** Where road graph tiles come from. The default reads files; tests and tools can supply their own. */
class BHARAT_API IBharatRoadGraphLoader
{
public:
	virtual ~IBharatRoadGraphLoader() = default;
	/**
	 * Fills OutTile for the tile at Coord. Returns false with an empty OutError when the tile simply has no roads
	 * (sea, park), and false with a message when the data exists but is broken.
	 */
	virtual bool LoadTile(const FIntPoint& Coord, FBharatRoadTile& OutTile, FString& OutError) = 0;
};

/** Reads <Directory>/tile_<x>_<y>.json, the layout Tools/MapPipeline export.py writes under Content/Data/Roads/<Map>. */
class BHARAT_API FBharatRoadGraphFileLoader : public IBharatRoadGraphLoader
{
public:
	explicit FBharatRoadGraphFileLoader(FString InDirectory) : Directory(MoveTemp(InDirectory)) {}
	virtual bool LoadTile(const FIntPoint& Coord, FBharatRoadTile& OutTile, FString& OutError) override;
	static FString TileFileName(const FIntPoint& Coord);
	const FString& GetDirectory() const { return Directory; }

private:
	FString Directory;
};

/** Loader over in-memory JSON per tile (automation tests, the debug command that loads a sample). */
class BHARAT_API FBharatRoadGraphMemoryLoader : public IBharatRoadGraphLoader
{
public:
	TMap<FIntPoint, FString> TilesJson;
	virtual bool LoadTile(const FIntPoint& Coord, FBharatRoadTile& OutTile, FString& OutError) override;
};
