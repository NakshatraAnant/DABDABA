// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"

class IConsoleObject;

#include "DabdabaRemoteConfigSubsystem.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FDabdabaRemoteConfigUpdated);

/**
 * Remote config (Firebase on phones; a JSON file named by DABDABA_REMOTE_CONFIG_FILE on dedicated servers). It is
 * functional configuration, not personal data, so it is fetched regardless of analytics consent (D-608). The key
 * "content_overrides" holds {"Table": {"Row": {"Field": value}}} and is fed to UDabdabaContentSubsystem, so balance
 * changes need no new build (CLAUDE.md: content is data).
 */
UCLASS()
class DABDABA_API UDabdabaRemoteConfigSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|RemoteConfig")
	int32 GetInt(FName Key, int32 Default) const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|RemoteConfig")
	float GetFloat(FName Key, float Default) const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|RemoteConfig")
	bool GetBool(FName Key, bool Default) const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|RemoteConfig")
	FString GetString(FName Key, const FString& Default) const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|RemoteConfig")
	bool HasKey(FName Key) const { return Values.Contains(Key); }

	/** Fetches now (respecting the provider's own throttling). */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|RemoteConfig")
	void Refresh();

	/** Replaces the values (fetch results, tests, the debug command) and broadcasts OnRemoteConfigUpdated. */
	void ApplyValues(const TMap<FString, FString>& NewValues, bool bReplaceAll);

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|RemoteConfig")
	FDabdabaRemoteConfigUpdated OnRemoteConfigUpdated;

	static constexpr const TCHAR* ContentOverridesKey = TEXT("content_overrides");

private:
	void LoadServerFile();
	bool Tick(float DeltaSeconds);

	TMap<FName, FString> Values;
	FTSTicker::FDelegateHandle TickHandle;
	double NextFetchAt = 0.0;
	/** Debug console command (registered only when DABDABA_WITH_DEBUG_COMMANDS). */
	IConsoleObject* DebugCommand = nullptr;
};
