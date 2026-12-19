// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "DabdabaHeistStageTrigger.generated.h"

class ADabdabaCharacter;
class UBoxComponent;

/** The place where one stage of a heist happens: lookout bench, gear drop, back door, vault, safe house. */
UCLASS(Blueprintable)
class DABDABA_API ADabdabaHeistStageTrigger : public AActor
{
	GENERATED_BODY()

public:
	ADabdabaHeistStageTrigger();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	bool Contains(const ADabdabaCharacter* Character) const;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|Heist") FName HeistId;
	/** Stage id from shops.json: scout, gear, entry, vault or getaway. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|Heist") FName Stage;
	UPROPERTY(VisibleAnywhere, Category = "Dabdaba|Heist") TObjectPtr<UBoxComponent> Box;
};
