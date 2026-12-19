// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "DabdabaHistoryMissionPoint.generated.h"

class USphereComponent;

/** What a mission point stands for in the level. */
UENUM(BlueprintType)
enum class EDabdabaHistoryPointKind : uint8
{
	/** Reach, stealth-avoid, escort and defend destinations. */
	Location,
	/** Witness scenes: the player stands and watches; nothing here can be fought. */
	Scene,
	/** A character the player speaks to. */
	Speaker,
	/** An item the player picks up (ItemId). Consumed once taken. */
	GatherItem,
	/** A container that hides carried items (ItemId names the container in Mechanics.ConcealmentItems). */
	Container,
	/** Checkpoint and start spawn. */
	Spawn
};

/**
 * A named spot in a history level. Objectives, checkpoints and dialogue refer to points by PointId (pt_maidan_crowd,
 * npc_madhav, ...), so levels and data stay in step: the editor script places one actor per id from
 * docs/history/quit_india_level.json, and the automation test checks every id the data uses.
 */
UCLASS(Blueprintable)
class DABDABA_API ADabdabaHistoryMissionPoint : public AActor
{
	GENERATED_BODY()

public:
	ADabdabaHistoryMissionPoint();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|History")
	FName PointId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|History")
	EDabdabaHistoryPointKind Kind = EDabdabaHistoryPointKind::Location;

	/** GatherItem: the item granted. Container: the container item id. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|History")
	FName ItemId;

	/** Arrival radius in centimetres. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|History", meta = (ClampMin = "50"))
	float Radius = 400.f;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|History")
	bool IsConsumed() const { return bConsumed; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|History")
	bool Contains(const FVector& Location) const;

	/** Server: hides a taken item for everyone; restored when a checkpoint restarts. */
	void SetConsumed(bool bInConsumed);

	/** Finds the first point with this id in the world. */
	static ADabdabaHistoryMissionPoint* Find(const UWorld* World, FName PointId);

protected:
	UFUNCTION()
	void OnRep_Consumed();

	UPROPERTY(ReplicatedUsing = OnRep_Consumed)
	bool bConsumed = false;

	UPROPERTY(VisibleAnywhere, Category = "Dabdaba|History")
	TObjectPtr<USphereComponent> Area;
};
