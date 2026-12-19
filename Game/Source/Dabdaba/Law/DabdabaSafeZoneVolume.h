// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Law/DabdabaLawTypes.h"

#include "DabdabaSafeZoneVolume.generated.h"

class UBoxComponent;
class USphereComponent;
class UPrimitiveComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FDabdabaSafeZonePawnEvent, ADabdabaSafeZoneVolume*, Zone, APawn*, Pawn);

/**
 * A safe zone (docs/01_Game_design.md: spawn station, hospitals, places of worship of every faith, the job centre and
 * the first 50 m around player homes). Inside, weapons are holstered and cannot be drawn or fired, nobody can be hurt
 * by another player and no robbery can start. Place one per site; homes use a sphere whose radius comes from
 * economy.json property.safe_zone_radius_m.
 */
UCLASS(Blueprintable)
class DABDABA_API ADabdabaSafeZoneVolume : public AActor
{
	GENERATED_BODY()

public:
	ADabdabaSafeZoneVolume();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnConstruction(const FTransform& Transform) override;

	/** True when the world point is inside the zone's shape. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Law")
	bool EncompassesPoint(const FVector& Point) const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Law")
	EDabdabaSafeZoneKind GetKind() const { return Kind; }

	/** Re-reads the radius for player homes from the content tables. */
	void ApplyDataRadius();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|Law")
	EDabdabaSafeZoneKind Kind = EDabdabaSafeZoneKind::SpawnStation;

	/** Sphere instead of a box; player homes always use a sphere. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|Law")
	bool bUseSphere = false;

	/** Shown on the HUD when the player enters ("Safe zone: City Hospital"). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|Law")
	FText DisplayName;

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Law")
	FDabdabaSafeZonePawnEvent OnPawnEntered;

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Law")
	FDabdabaSafeZonePawnEvent OnPawnLeft;

	UBoxComponent* GetBox() const { return Box; }
	USphereComponent* GetSphere() const { return Sphere; }

protected:
	UFUNCTION()
	void HandleBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UFUNCTION()
	void HandleEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);

	void UpdateShapes();

	UPROPERTY(VisibleAnywhere, Category = "Dabdaba|Law")
	TObjectPtr<UBoxComponent> Box;

	UPROPERTY(VisibleAnywhere, Category = "Dabdaba|Law")
	TObjectPtr<USphereComponent> Sphere;
};
