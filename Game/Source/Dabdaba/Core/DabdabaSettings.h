// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"

#include "DabdabaSettings.generated.h"

/** A city server shown on the title screen (Title mockup). Live player counts come from the backend. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaCityServerEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Servers")
	FString ServerId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Servers")
	FText DisplayName;

	/** Empty while the city is not open yet ("Opens in Season 6"). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Servers")
	FText ClosedReason;
};

/**
 * Project settings (Project Settings > Game > Dabdaba). Secrets never go here: the server's http key is read from the
 * DABDABA_NAKAMA_HTTP_KEY environment variable at runtime (CLAUDE.md: "No secrets in code").
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Dabdaba"))
class DABDABA_API UDabdabaSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UDabdabaSettings();

	static const UDabdabaSettings* Get() { return GetDefault<UDabdabaSettings>(); }

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** Nakama host. Overridden by the DABDABA_NAKAMA_URL environment variable or -NakamaUrl= on the command line. */
	UPROPERTY(Config, EditAnywhere, Category = "Backend")
	FString NakamaUrl = TEXT("http://127.0.0.1:7350");

	/** Nakama server key used by clients to open sessions. Public by design in Nakama; not a secret. */
	UPROPERTY(Config, EditAnywhere, Category = "Backend")
	FString NakamaServerKey = TEXT("defaultkey");

	UPROPERTY(Config, EditAnywhere, Category = "Backend", meta = (ClampMin = "1", ClampMax = "60"))
	float RequestTimeoutSeconds = 10.f;

	UPROPERTY(Config, EditAnywhere, Category = "Servers")
	TArray<FDabdabaCityServerEntry> CityServers;

	/** FIR level cap for version 1 (DECISIONS.md D-024). Remote config key law.max_fir_level overrides it. */
	UPROPERTY(Config, EditAnywhere, Category = "Law", meta = (ClampMin = "1", ClampMax = "5"))
	int32 MaxFirLevel = 4;

	/** Map the client loads after login when no city server is chosen yet (front end). */
	UPROPERTY(Config, EditAnywhere, Category = "Maps")
	FSoftObjectPath FrontEndMap;

	UPROPERTY(Config, EditAnywhere, Category = "Maps")
	FSoftObjectPath CityMap;

	/** Resolves NakamaUrl with environment and command-line overrides applied. */
	FString ResolveNakamaUrl() const;
};
