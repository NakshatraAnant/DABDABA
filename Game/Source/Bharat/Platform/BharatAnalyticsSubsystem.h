// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"

class IConsoleObject;

#include "BharatAnalyticsSubsystem.generated.h"

/**
 * Firebase Analytics, only with consent (docs/02 "Privacy"). Events carry gameplay facts only, never names, chat or
 * free text, which keeps the data inventory short. Names and values are trimmed to Firebase's limits here so a bad
 * call never silently drops an event on the device.
 */
UCLASS()
class BHARAT_API UBharatAnalyticsSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Contract surface (docs/dev/CONTRACTS.md section 9). Dropped without consent. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Analytics")
	void LogEvent(FName EventName, const TMap<FString, FString>& Params);

	UFUNCTION(BlueprintPure, Category = "Bharat|Analytics")
	bool IsCollecting() const;

	/** Number of events accepted since start (tests and the debug command). */
	int32 GetAcceptedEventCount() const { return AcceptedEvents; }

	/** Firebase rules: starts with a letter, [A-Za-z0-9_], at most 40 characters. Returns empty when unusable. */
	static FString SanitiseName(const FString& Name);

	/** Firebase keeps at most 100 characters of a parameter value. */
	static FString SanitiseValue(const FString& Value);

private:
	int32 AcceptedEvents = 0;
	/** Debug console command (registered only when BHARAT_WITH_DEBUG_COMMANDS). */
	IConsoleObject* DebugCommand = nullptr;
};
