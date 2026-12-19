// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"

#include "DabdabaLawSettings.generated.h"

class ADabdabaEvidenceActor;
class ADabdabaRoadblock;
class AAIController;

/**
 * Classes the law, police AI and combat systems spawn (Project Settings > Game > Dabdaba Law). Designers point these
 * at Blueprint children with meshes, animations and State Tree assets; see docs/manual/WS-F.md.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Dabdaba Law"))
class DABDABA_API UDabdabaLawSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** NPC police officer (a Blueprint child of ADabdabaCharacter whose AI controller is ADabdabaPoliceAIController). */
	UPROPERTY(Config, EditAnywhere, Category = "Police AI")
	TSoftClassPtr<APawn> NpcPoliceClass;

	/** NPC special unit officer for FIR 4 (carries the police carbine). Falls back to NpcPoliceClass. */
	UPROPERTY(Config, EditAnywhere, Category = "Police AI")
	TSoftClassPtr<APawn> NpcSpecialUnitClass;

	/** Police jeep the NPCs drive (a Blueprint child of ADabdabaVehiclePawn). */
	UPROPERTY(Config, EditAnywhere, Category = "Police AI")
	TSoftClassPtr<APawn> NpcPoliceVehicleClass;

	UPROPERTY(Config, EditAnywhere, Category = "Police AI")
	TSoftClassPtr<ADabdabaRoadblock> RoadblockClass;

	UPROPERTY(Config, EditAnywhere, Category = "Evidence")
	TSoftClassPtr<ADabdabaEvidenceActor> CasingClass;

	/** Vendor cart spawned by the street-food vendor job. */
	UPROPERTY(Config, EditAnywhere, Category = "Jobs")
	TSoftClassPtr<AActor> VendorCartClass;
};
