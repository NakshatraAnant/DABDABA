// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "World/DabdabaRoadGraph.h"
#include "World/DabdabaWorldTypes.h"

#include "DabdabaTrafficTypes.generated.h"

class UStaticMesh;
class USkeletalMesh;
class UAnimationSharingSetup;
class UAnimInstance;
class UStateTree;

/**
 * Identity of one ambient NPC: spawn tile, population epoch and index. Every phone (and the server) derives the
 * same NPC kind from it, which is what lets a local NPC become a networked actor when a player interacts with it.
 */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaTrafficAgentRef
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Traffic") FIntPoint Tile = FIntPoint::ZeroValue;
	UPROPERTY(BlueprintReadOnly, Category = "Traffic") int64 Epoch = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Traffic") int32 Index = INDEX_NONE;
	UPROPERTY(BlueprintReadOnly, Category = "Traffic") bool bPedestrian = false;

	bool IsValid() const { return Index != INDEX_NONE; }
	bool operator==(const FDabdabaTrafficAgentRef& Other) const
	{
		return Tile == Other.Tile && Epoch == Other.Epoch && Index == Other.Index && bPedestrian == Other.bPedestrian;
	}
	friend uint32 GetTypeHash(const FDabdabaTrafficAgentRef& Ref)
	{
		return HashCombine(HashCombine(GetTypeHash(Ref.Tile), GetTypeHash(Ref.Epoch)), GetTypeHash(Ref.Index * 2 + (Ref.bPedestrian ? 1 : 0)));
	}
	FString ToString() const { return FString::Printf(TEXT("%s(%d,%d)/e%lld/#%d"), bPedestrian ? TEXT("ped") : TEXT("car"), Tile.X, Tile.Y, Epoch, Index); }
};

UENUM(BlueprintType)
enum class EDabdabaPromotionReason : uint8
{
	Crash,
	Robbery,
	Witness,
	Interaction
};

/**
 * Art for ambient traffic and crowds, kept out of code so the art team swaps it freely. One asset at
 * /Game/World/Traffic/DA_TrafficVisuals (docs/manual/WS-E.md).
 */
UCLASS(BlueprintType)
class DABDABA_API UDabdabaTrafficVisualSet : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	static constexpr const TCHAR* AssetPath = TEXT("/Game/World/Traffic/DA_TrafficVisuals.DA_TrafficVisuals");

	/** Light static mesh per vehicle row (no interior, merged wheels) for ambient cars. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traffic")
	TMap<FName, TSoftObjectPtr<UStaticMesh>> VehicleMeshes;

	/** Full Chaos vehicle Blueprint per vehicle row (a subclass of ADabdabaVehiclePawn), spawned on promotion. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traffic")
	TMap<FName, TSoftClassPtr<AActor>> PromotedVehicleClasses;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crowd")
	TArray<TSoftObjectPtr<USkeletalMesh>> PedestrianMeshes;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crowd")
	TSoftClassPtr<UAnimInstance> PedestrianAnimClass;

	/** Daily routine State Tree (schema in docs/manual/WS-E.md). Without it pedestrians use the built-in routine. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crowd")
	TSoftObjectPtr<UStateTree> PedestrianStateTree;

	/** Walkers shared by the near crowd (the Animation Sharing plugin, docs/manual/M13_look.md). Optional. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crowd")
	TSoftObjectPtr<UAnimationSharingSetup> SharedAnimation;

	/** Simple people for 60 to 150 m, whose walk is played by the material. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crowd")
	TArray<TSoftObjectPtr<UStaticMesh>> FarWalkerMeshes;

	/** One flat card, 1.7 m high, for people farther away. Its material picks a person from an atlas. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crowd")
	TSoftObjectPtr<UStaticMesh> CrowdCard;

	static UDabdabaTrafficVisualSet* Load();
};

/** Daily routine kinds (who an ambient pedestrian is). Chosen from the agent seed, so every phone agrees. */
UENUM(BlueprintType)
enum class EDabdabaCrowdRoutine : uint8
{
	Commuter,
	Shopper,
	Vendor,
	Jogger,
	Elder,
	Student
};

/** Where a routine wants to be: chosen from the footpath graph by the crowd subsystem. */
UENUM(BlueprintType)
enum class EDabdabaCrowdActivity : uint8
{
	Wander,
	Commute,
	Shop,
	Work,
	Exercise,
	Rest,
	Shelter,
	Flee
};

/**
 * Deterministic population of a tile: kinds and spawn positions from the tile seed alone (plus the road graph for
 * positions), shared by the client simulation and the server's promotion checks.
 */
struct DABDABA_API FDabdabaTrafficPopulation
{
	static constexpr uint32 CarStreamBase = 16;
	static constexpr uint32 PedestrianStreamBase = 0x10000;

	static uint64 AgentSeed(const FDabdabaTrafficSettingsRow& Settings, const FDabdabaTrafficAgentRef& Ref);

	/** Vehicle row of a car agent, from npc_vehicle_mix weights (first draw of the agent's generator). */
	static FName PickVehicleRow(uint64 AgentSeed, const TArray<TPair<FName, float>>& Mix);

	/** Routine of a pedestrian agent. */
	static EDabdabaCrowdRoutine PickRoutine(uint64 AgentSeed);

	/** Spawn lane and distance for a car (second and third draws), weighted by lane length. Respawn bumps the stream. */
	static bool PickLaneSpawn(uint64 AgentSeed, int32 Respawn, const FDabdabaRoadTile& Tile, int32& OutLane, float& OutDistance);

	/** Spawn footpath and distance for a pedestrian. */
	static bool PickFootpathSpawn(uint64 AgentSeed, int32 Respawn, const FDabdabaRoadTile& Tile, int32& OutPath, float& OutDistance);

	/** Hour factor for cars or pedestrians from TrafficHourlyDensity (linear between hours). */
	static float HourFactor(const UDataTable* HourlyTable, float GameHour, bool bPedestrians);
};
