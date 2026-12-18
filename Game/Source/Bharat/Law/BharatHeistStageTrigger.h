// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "BharatHeistStageTrigger.generated.h"

class ABharatCharacter;
class UBoxComponent;

/** The place where one stage of a heist happens: lookout bench, gear drop, back door, vault, safe house. */
UCLASS(Blueprintable)
class BHARAT_API ABharatHeistStageTrigger : public AActor
{
	GENERATED_BODY()

public:
	ABharatHeistStageTrigger();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	bool Contains(const ABharatCharacter* Character) const;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bharat|Heist") FName HeistId;
	/** Stage id from shops.json: scout, gear, entry, vault or getaway. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bharat|Heist") FName Stage;
	UPROPERTY(VisibleAnywhere, Category = "Bharat|Heist") TObjectPtr<UBoxComponent> Box;
};
