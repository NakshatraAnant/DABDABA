// Copyright DABDABA. All rights reserved.

#include "History/DabdabaHistorySessionLauncher.h"

#include "Engine/World.h"
#include "HAL/PlatformMisc.h"
#include "History/DabdabaHistoryMissionDefinition.h"
#include "History/DabdabaHistorySubsystem.h"
#include "History/DabdabaHistoryTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "UObject/UObjectGlobals.h"

bool UDabdabaHistorySessionLauncher::ShouldCreateSubsystem(UObject* Outer) const
{
	return IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

void UDabdabaHistorySessionLauncher::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	MapLoadedHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &UDabdabaHistorySessionLauncher::HandleMapLoaded);
}

void UDabdabaHistorySessionLauncher::Deinitialize()
{
	FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(MapLoadedHandle);
	Super::Deinitialize();
}

FString UDabdabaHistorySessionLauncher::MakeLevelUrl(const FString& LevelPackage, FName MissionId)
{
	if (!FPackageName::IsValidLongPackageName(LevelPackage) || MissionId.IsNone())
	{
		return FString();
	}
	return FString::Printf(TEXT("%s?game=/Script/Dabdaba.DabdabaHistoryGameMode?mission=%s"), *LevelPackage, *MissionId.ToString());
}

void UDabdabaHistorySessionLauncher::HandleMapLoaded(UWorld* World)
{
	if (bLaunched || !World)
	{
		return;
	}
	FString MissionText = FPlatformMisc::GetEnvironmentVariable(TEXT("DABDABA_HISTORY_MISSION_ID"));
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
	const UDabdabaHistorySubsystem* History = World->GetSubsystem<UDabdabaHistorySubsystem>();
	const UDabdabaHistoryMissionDefinition* Mission = History ? History->GetMission(MissionId) : nullptr;
	const FString Url = Mission ? MakeLevelUrl(Mission->Level.GetLongPackageName(), MissionId) : FString();
	if (Url.IsEmpty())
	{
		// Better no server than a city server under a history ticket; the deployment shows as failed.
		UE_LOG(LogDabdabaHistory, Error, TEXT("Cannot open history mission '%s': shutting down"), *MissionText);
		FPlatformMisc::RequestExit(false);
		return;
	}
	UE_LOG(LogDabdabaHistory, Log, TEXT("Opening history mission %s"), *MissionText);
	World->ServerTravel(Url, true);
}
