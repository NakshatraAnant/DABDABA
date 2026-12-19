// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "DabdabaHistorySessionLauncher.generated.h"

class UWorld;

/**
 * Turns a freshly deployed dedicated server into a history session. The same server build runs the city and the
 * missions; the backend sets DABDABA_HISTORY_MISSION_ID on session servers, and this opens that mission's level with
 * ADabdabaHistoryGameMode instead of the city map.
 */
UCLASS()
class DABDABA_API UDabdabaHistorySessionLauncher : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Map URL for a mission level, including the game mode. Empty if the level is not a game map path. */
	static FString MakeLevelUrl(const FString& LevelPackage, FName MissionId);

private:
	void HandleMapLoaded(UWorld* World);

	FDelegateHandle MapLoadedHandle;
	bool bLaunched = false;
};
