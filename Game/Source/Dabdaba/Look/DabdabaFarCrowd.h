// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "MassEntityTypes.h"
#include "Subsystems/WorldSubsystem.h"

#include "DabdabaFarCrowd.generated.h"

class UInstancedStaticMeshComponent;

/** One walker of the far crowd: a footpath, and where on it the walk began. */
USTRUCT()
struct FDabdabaFarWalkerFragment : public FMassFragment
{
	GENERATED_BODY()

	FIntPoint Tile = FIntPoint::ZeroValue;
	int32 Path = INDEX_NONE;
	float Start = 0.f;
	float Speed = 130.f;
	uint8 Kind = 0;
};

/**
 * The crowd beyond the full pedestrians of UDabdabaCrowdSubsystem: Mass entities drawn as instances, first as simple
 * animated walkers and farther away as flat cards (LookRules CrowdRing). A walker's place is a function of the server
 * clock and its tile's seed, so all phones see the same people and nothing is sent.
 */
UCLASS()
class DABDABA_API UDabdabaFarCrowdSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Distance along a path of some length after walking to and fro, and whether the walker faces forward. */
	static float WalkTo(float Start, float Speed, double ServerSeconds, float Length, bool& bOutForward);

private:
	void UpdateTiles(const FVector& View, int32 MaxWalkers);
	void RemoveTile(const FIntPoint& Tile);
	void Draw(const FVector& View, int32 MaxWalkers, int32 MaxCards);
	bool PrepareMeshes();

	TMap<FIntPoint, TArray<FMassEntityHandle>> Tiles;
	float SecondsSinceTiles = 100.f;
	float SecondsSinceDraw = 100.f;
	bool bLookedForMeshes = false;

	UPROPERTY(Transient) TObjectPtr<AActor> Holder;
	/** One per far walker mesh of DA_TrafficVisuals, then one for the cards. */
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Meshes;
};
