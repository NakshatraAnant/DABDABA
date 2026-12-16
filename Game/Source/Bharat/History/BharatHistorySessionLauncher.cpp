// Copyright [Working title]. All rights reserved.

#include "History/BharatHistorySessionLauncher.h"

#include "Engine/World.h"
#include "HAL/PlatformMisc.h"
#include "History/BharatHistoryMissionDefinition.h"
#include "History/BharatHistorySubsystem.h"
#include "History/BharatHistoryTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "UObject/UObjectGlobals.h"

bool UBharatHistorySessionLauncher::ShouldCreateSubsystem(UObject* Outer) const
{
	return IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

void UBharatHistorySessionLauncher::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	MapLoadedHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &UBharatHistorySessionLauncher::HandleMapLoaded);
}

void UBharatHistorySessionLauncher::Deinitialize()
{
	FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(MapLoadedHandle);
	Super::Deinitialize();
}

FString UBharatHistorySessionLauncher::MakeLevelUrl(const FString& LevelPackage, FName MissionId)
{
	if (!FPackageName::IsValidLongPackageName(LevelPackage) || MissionId.IsNone())
	{
		return FString();
	}
	return FString::Printf(TEXT("%s?game=/Script/Bharat.BharatHistoryGameMode?mission=%s"), *LevelPackage, *MissionId.ToString());
}

void UBharatHistorySessionLauncher::HandleMapLoaded(UWorld* World)
{
	if (bLaunched || !World)
	{
		return;
	}
	FString MissionText = FPlatformMisc::GetEnvironmentVariable(TEXT("BHARAT_HISTORY_MISSION_ID"));
	if (MissionText.IsEmpty())
	{
		FParse::Value(FCommandLine::Get(), TEXT("HistoryMission="), MissionText);
	}
	if (MissionText.IsEmpty())
	{
		// An ordinary city server.
		return;
	}
	// Once only: the mission level's own load calls this again.
	bLaunched = true;
	const FName MissionId(*MissionText);
	const UBharatHistorySubsystem* History = World->GetSubsystem<UBharatHistorySubsystem>();
	const UBharatHistoryMissionDefinition* Mission = History ? History->GetMission(MissionId) : nullptr;
	const FString Url = Mission ? MakeLevelUrl(Mission->Level.GetLongPackageName(), MissionId) : FString();
	if (Url.IsEmpty())
	{
		// Better no server than a city server under a history ticket; the deployment shows as failed.
		UE_LOG(LogBharatHistory, Error, TEXT("Cannot open history mission '%s': shutting down"), *MissionText);
		FPlatformMisc::RequestExit(false);
		return;
	}
	UE_LOG(LogBharatHistory, Log, TEXT("Opening history mission %s"), *MissionText);
	World->ServerTravel(Url, true);
}
