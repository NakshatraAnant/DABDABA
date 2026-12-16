// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Rules/HistoryMechanics.h"

#include "BharatHistoryDetectionVan.generated.h"

class UStaticMeshComponent;

/**
 * A direction-finding van. The vans stand for the hunt for the station: the record says an informant led the police to
 * it (docs/history/quit_india_secret_radio.md), and the debrief tells the player so. The game mode gathers the
 * bearings of all vans and tells them where to drive.
 */
UCLASS(Blueprintable)
class BHARAT_API ABharatHistoryDetectionVan : public AActor
{
	GENERATED_BODY()

public:
	ABharatHistoryDetectionVan();

	virtual void BeginPlay() override;

	/** Server: drives towards a point in the level plane, following the ground. */
	void DriveTowards(const bharat::rules::history::FDirectionFindingConfig& Config, const bharat::rules::history::FVec2& TargetMetres, float DeltaSeconds);

	/** Server: back to where it was placed (checkpoint restart). */
	void ResetToStart();

protected:
	UPROPERTY(VisibleAnywhere, Category = "Bharat|History")
	TObjectPtr<UStaticMeshComponent> Mesh;

	FTransform StartTransform;
};
