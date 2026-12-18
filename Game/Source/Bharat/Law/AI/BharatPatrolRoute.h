// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "BharatPatrolRoute.generated.h"

class UStaticMeshComponent;

/** A beat an NPC constable walks. Move the point handles in the viewport; dispatch keeps one officer on it while players are near. */
UCLASS(Blueprintable)
class BHARAT_API ABharatPatrolRoute : public AActor
{
	GENERATED_BODY()

public:
	ABharatPatrolRoute();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	int32 GetPointCount() const { return Points.Num(); }
	/** World location of a point; the actor's location for an empty route. */
	FVector GetPoint(int32 Index) const;

	/** Points relative to the actor, walked in a loop. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bharat|Police AI", meta = (MakeEditWidget = true))
	TArray<FVector> Points;
};

/** Barriers across a road, placed by dispatch ahead of a fleeing vehicle and removed after law.roadblock_lifetime_s. */
UCLASS(Blueprintable)
class BHARAT_API ABharatRoadblock : public AActor
{
	GENERATED_BODY()

public:
	ABharatRoadblock();

protected:
	UPROPERTY(VisibleAnywhere, Category = "Bharat|Police AI") TObjectPtr<UStaticMeshComponent> Barrier;
};
