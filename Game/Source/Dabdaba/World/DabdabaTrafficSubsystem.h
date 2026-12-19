// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "World/DabdabaTrafficTypes.h"

#include "DabdabaTrafficSubsystem.generated.h"

class ADabdabaTrafficVehicleActor;

/** One ambient car on this phone. */
struct FDabdabaTrafficAgent
{
	FDabdabaTrafficAgentRef Ref;
	uint64 Seed = 0;
	FName VehicleRow;
	bool bTwoWheeler = false;
	/** Tile and lane the car is driving on now (it may have left its spawn tile). */
	FIntPoint LaneTile = FIntPoint::ZeroValue;
	int32 LaneIndex = INDEX_NONE;
	float DistanceAlong = 0.f;
	float SpeedMs = 0.f;
	float DesiredSpeedMs = 10.f;
	float LengthCm = 400.f;
	/** Sideways offset (cm) when pulling aside for a horn. */
	float LateralOffsetCm = 0.f;
	float HornDelay = -1.f;
	float HornUrge = 0.f;
	int32 Respawns = 0;
	bool bSuppressed = false;
	FVector Position = FVector::ZeroVector;
	FVector Direction = FVector::ForwardVector;
	TWeakObjectPtr<ADabdabaTrafficVehicleActor> Actor;
};

/**
 * Ambient traffic simulated on each phone (docs/02_Technical_design.md, "What is networked"): cars are generated per
 * 256 m tile from a shared seed and the population epoch of the server clock, drive the road graph's lanes with car
 * following, obey signals synced to server time, thicken in rush hours, thin out in rain, react to horns and yield to
 * player vehicles. The device's graphics tier caps how many are simulated. Nothing here is replicated; a car becomes
 * a networked vehicle only when a player interacts with it (RequestPromotion).
 */
UCLASS()
class DABDABA_API UDabdabaTrafficSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Every NPC within the horn radius in front of the horn reacts after a short, seeded delay. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Traffic")
	void NotifyHorn(const FVector& Location, const FVector& Forward);

	/** Asks the server to turn a local NPC into a networked actor (crash, robbery, witness). */
	void RequestPromotion(const FDabdabaTrafficAgentRef& Ref, EDabdabaPromotionReason Reason);

	/** Hides the local copy of an agent while its promoted, networked twin exists (called by promoted actors). */
	void SetAgentSuppressed(const FDabdabaTrafficAgentRef& Ref, bool bSuppressed);

	/** Nearest ambient car to a point within a radius, for robbery and witness interactions. */
	bool FindNearestAgent(const FVector& Location, float RadiusCm, FDabdabaTrafficAgentRef& OutRef, FTransform& OutTransform) const;

	/** Current transform of an agent (false if not simulated on this phone). */
	bool GetAgentTransform(const FDabdabaTrafficAgentRef& Ref, FTransform& OutTransform, FVector& OutVelocity) const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Traffic")
	int32 GetAgentCount() const { return Agents.Num(); }

	/** Turns the simulation on or off (debug command, cut-scenes, history sessions). */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Traffic")
	void SetEnabled(bool bInEnabled);

	/** Moves the view centre (tests; normally the local player's camera). */
	void SetViewOverride(const FVector& Location) { ViewOverride = Location; bHasViewOverride = true; }

	/** Steps the simulation by a fixed time (tests). */
	void StepSimulation(float DeltaSeconds);

	/** Maximum cars this device simulates (graphics tier GetMaxCars). */
	int32 GetCarCap() const;

private:
	void UpdateTiles(const FVector& ViewLocation, int64 ServerSeconds);
	void PopulateTile(const FIntPoint& Tile, int64 Epoch, int32 Count);
	bool SpawnAgentOnTile(FDabdabaTrafficAgent& Agent, const FDabdabaRoadTile& Tile);
	void StepAgent(FDabdabaTrafficAgent& Agent, float Dt, double ServerSeconds);
	void ContinueOntoNextLane(FDabdabaTrafficAgent& Agent);
	void UpdateActors(const FVector& ViewLocation);
	FVector GetViewLocation() const;
	float DemandForTile(const FIntPoint& Tile, float GameHour, float Rain);
	void RebuildMix();

	struct FActiveTile
	{
		int64 Epoch = 0;
		int32 Count = 0;
	};

	TArray<FDabdabaTrafficAgent> Agents;
	TMap<FIntPoint, FActiveTile> ActiveTiles;
	TSet<FDabdabaTrafficAgentRef> Suppressed;
	TArray<TPair<FName, float>> Mix;
	TSet<FName> TwoWheelerRows;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ADabdabaTrafficVehicleActor>> ActorPool;

	struct FObstacle
	{
		FVector Position;
		FVector Velocity;
	};
	TArray<FObstacle> Obstacles;

	float Accumulator = 0.f;
	float SecondsSinceTileUpdate = 100.f;
	bool bEnabled = true;
	bool bHasViewOverride = false;
	FVector ViewOverride = FVector::ZeroVector;
	static constexpr float FixedStep = 0.1f;
};
