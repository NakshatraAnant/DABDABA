// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "DabdabaJobPoint.generated.h"

UENUM(BlueprintType)
enum class EDabdabaJobPointKind : uint8
{
	/** Auto stands, stations, hotel fronts: where NPC passengers wait and get off. */
	Fare,
	/** Restaurants and shops that send deliveries. */
	DeliveryPickup,
	/** Doors that receive deliveries. */
	DeliveryDrop,
	CourierPickup,
	CourierDrop,
	/** A garage bay where NPC customers bring broken vehicles. */
	RepairBay
};

/** A place in the city that jobs use. Level designers scatter them; the job subsystem picks trips between them. */
UCLASS(Blueprintable)
class DABDABA_API ADabdabaJobPoint : public AActor
{
	GENERATED_BODY()

public:
	ADabdabaJobPoint();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|Jobs")
	EDabdabaJobPointKind Kind = EDabdabaJobPointKind::Fare;

	/** Shown to the player: "Terminus gate 2". Fictional or generic names only. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|Jobs")
	FText DisplayName;
};
