// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Economy/DabdabaInteractable.h"
#include "GameFramework/Actor.h"
#include "Rules/HistoryMechanics.h"

#include "DabdabaStoryActors.generated.h"

class UBoxComponent;
class USkeletalMeshComponent;
class USceneComponent;

/**
 * A place or a person of the story. The objectives in data/tables/campaign.json name points by id; a route or a search
 * uses several points with the same id and indices from 0. Level designers place them (MANUAL_STEPS.md lists them all).
 */
UCLASS(Blueprintable)
class DABDABA_API ADabdabaStoryPoint : public AActor, public IDabdabaInteractable
{
	GENERATED_BODY()

public:
	ADabdabaStoryPoint();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual FText GetInteractionLabel(APawn* User) const override;
	virtual bool CanInteract(APawn* User) const override;
	virtual void Interact(APawn* User) override;

	bool Contains(const FVector& Location) const;
	/** Server check: near enough to use, with a little room for movement on the way. */
	bool IsInReach(const FVector& Location) const;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|Story") FName PointId;
	/** Order of a gate on a route, or which clue this is. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|Story", meta = (ClampMin = "0", ClampMax = "30")) int32 Index = 0;
	/** Getting this close counts as having arrived, in centimetres. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|Story", meta = (ClampMin = "100")) float RadiusCm = 300.f;
	/** Using the point reports this story event, for example each bucket passed along the line. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|Story") FName EventId;
	/** A row of the Vehicles table that waits here for the player while a drive that starts here runs. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|Story") FName VehicleRow;

protected:
	UPROPERTY(VisibleAnywhere, Category = "Dabdaba|Story") TObjectPtr<USceneComponent> Root;
	/** The person or thing the player uses. Optional. */
	UPROPERTY(VisibleAnywhere, Category = "Dabdaba|Story") TObjectPtr<USkeletalMeshComponent> Figure;
	UPROPERTY(VisibleAnywhere, Category = "Dabdaba|Story") TObjectPtr<UBoxComponent> Reach;
};

/**
 * A watchman. He walks between his waypoints and grows suspicious of a player he sees; running makes it worse. Nobody
 * can fight him, and being seen only sends the player back. Only objectives of kind stealth_avoid ask him.
 */
UCLASS(Blueprintable)
class DABDABA_API ADabdabaStoryGuard : public AActor
{
	GENERATED_BODY()

public:
	ADabdabaStoryGuard();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

	/** Server: one step for one player. Returns true when he has recognised an intruder. */
	bool Observe(const APawn& Intruder, dabdaba::rules::history::FStealthState& State, float DeltaSeconds) const;

	/** The objectives he guards, by point id: "story_back_wall", "story_lane_exit". */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|Story") TArray<FName> GuardedPoints;
	/** Waypoints relative to where he is placed. With none he stands still. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|Story", meta = (MakeEditWidget = "true")) TArray<FVector> Patrol;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|Story", meta = (ClampMin = "0")) float WalkSpeedCms = 110.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|Story", meta = (ClampMin = "0")) float PauseSeconds = 3.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|Story", meta = (ClampMin = "1")) float ViewRangeM = 14.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|Story", meta = (ClampMin = "5", ClampMax = "180")) float ViewHalfAngleDeg = 50.f;

protected:
	UPROPERTY(VisibleAnywhere, Category = "Dabdaba|Story") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "Dabdaba|Story") TObjectPtr<USkeletalMeshComponent> Figure;

private:
	TArray<FVector> Route;
	int32 NextStop = 0;
	float PauseLeft = 0.f;
};
