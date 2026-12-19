// Copyright Dabdaba project. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"

#include "DabdabaNetSettings.generated.h"

DABDABA_API DECLARE_LOG_CATEGORY_EXTERN(LogDabdabaNet, Log, All);

/** Project Settings > Game > Dabdaba Net. */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Dabdaba Net"))
class DABDABA_API UDabdabaNetSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** Players and vehicles replicate up to this distance (docs/02_Technical_design.md, "Networking"). */
	UPROPERTY(Config, EditAnywhere, Category = "Relevancy", meta = (ClampMin = "1000", Units = "cm"))
	float PlayerAndVehicleDistance = 25000.f;

	/** Dropped items, props, evidence and anything tagged SmallObjectTag. */
	UPROPERTY(Config, EditAnywhere, Category = "Relevancy", meta = (ClampMin = "500", Units = "cm"))
	float SmallObjectDistance = 8000.f;

	UPROPERTY(Config, EditAnywhere, Category = "Relevancy")
	FName SmallObjectTag = TEXT("DabdabaSmallObject");

	/** How often the city server saves each character through srv_character_save. */
	UPROPERTY(Config, EditAnywhere, Category = "Session", meta = (ClampMin = "10", Units = "s"))
	float SaveIntervalSeconds = 60.f;

	/** How often play time is reported. Nakama accepts at most 300 seconds per heartbeat. */
	UPROPERTY(Config, EditAnywhere, Category = "Session", meta = (ClampMin = "10", ClampMax = "300", Units = "s"))
	float HeartbeatIntervalSeconds = 60.f;

	/** A join is refused when Nakama has not answered after this long. */
	UPROPERTY(Config, EditAnywhere, Category = "Session", meta = (ClampMin = "2", Units = "s"))
	float LoginTimeoutSeconds = 15.f;

	/** City server the client joins when the server list names none, as host:port. */
	UPROPERTY(Config, EditAnywhere, Category = "Session")
	FString DefaultCityAddress = TEXT("127.0.0.1:7777");

	/** PlayerStartTag of the arrival spots for new characters (the railway station). */
	UPROPERTY(Config, EditAnywhere, Category = "Spawn")
	FName StationStartTag = TEXT("Station");

	/** PlayerStartTag of the hospital beds. */
	UPROPERTY(Config, EditAnywhere, Category = "Spawn")
	FName HospitalStartTag = TEXT("Hospital");

	/** A home's player start is tagged with this prefix and the flat or room id from properties.json. */
	UPROPERTY(Config, EditAnywhere, Category = "Spawn")
	FString HomeStartPrefix = TEXT("Home.");
};
