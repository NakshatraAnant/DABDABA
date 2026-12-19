// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "DabdabaHeritageSite.generated.h"

class ADabdabaSafeZoneVolume;
class USceneComponent;
class USphereComponent;
class UStaticMeshComponent;
class UPrimitiveComponent;

/**
 * A plaque, memorial or mission trigger at a real dataset place in the live city (docs/05, "How a flashback connects to
 * the modern game"). WS-B's editor scripts place one per dataset row with PlaceId set; MissionId is set where a mission
 * exists. Entering the trigger offers the mission through the phone's history guide. A site marked bSafeZone (every
 * place of worship, every memorial) spawns a Law safe-zone volume of the same radius.
 */
UCLASS(Blueprintable)
class DABDABA_API ADabdabaHeritageSite : public AActor
{
	GENERATED_BODY()

public:
	ADabdabaHeritageSite();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Dataset id, H001-H128. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|History")
	FName PlaceId;

	/** Mission offered here (history_missions.json id), or None for a plaque only. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|History")
	FName MissionId;

	/** Places of worship of every faith and memorials are safe zones in every era. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|History")
	bool bSafeZone = true;

	/** Marks the site as a place of worship (safe-zone kind and the HUD label). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|History")
	bool bPlaceOfWorship = false;

	/** Trigger and safe-zone radius in centimetres. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|History", meta = (ClampMin = "100"))
	float TriggerRadius = 1500.f;

	/** Stops of a guided tour, relative to the site. With fewer than three, four stops on a ring are used. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|History", meta = (MakeEditWidget))
	TArray<FVector> TourStops;

	/** Tour stops in world space, in walking order. */
	TArray<FVector> GetTourStops() const;

	/** City server id this site lives on (from DABDABA_SERVER_ID on the dedicated server); used for the return spot. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Dabdaba|History")
	FString CityServerId;

	/** Plaque text from the dataset row: name, date and summary. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|History")
	FText GetPlaqueText() const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|History")
	bool OffersMission() const { return !MissionId.IsNone(); }

	/** True if the location is inside the trigger. Used by CanStartMission. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|History")
	bool ContainsLocation(const FVector& Location) const;

protected:
	UFUNCTION()
	void HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UFUNCTION()
	void HandleEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);

	UPROPERTY(VisibleAnywhere, Category = "Dabdaba|History")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, Category = "Dabdaba|History")
	TObjectPtr<USphereComponent> Trigger;

	/** Plaque mesh; WS-B assigns the plaque or memorial mesh. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dabdaba|History")
	TObjectPtr<UStaticMeshComponent> Plaque;

	UPROPERTY(Transient)
	TObjectPtr<ADabdabaSafeZoneVolume> SpawnedSafeZone;
};
