// Copyright DABDABA. All rights reserved.

#include "Look/DabdabaLookCapture.h"

#include "Camera/CameraActor.h"
#include "Core/DabdabaContentSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "History/DabdabaHistoryTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Look/DabdabaLookSubsystem.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Platform/DabdabaGraphicsTierSubsystem.h"
#include "UnrealClient.h"
#include "WorldPartition/WorldPartitionSubsystem.h"

namespace DabdabaLookCapturePrivate
{
	/** Streaming, then crowds, lamps and the sky capture, need a moment before the picture is fair. */
	constexpr double StreamSecondsMin = 5.0;
	constexpr double StreamSecondsMax = 120.0;
	constexpr double SettleSeconds = 15.0;
	constexpr double SaveSecondsMax = 30.0;

	FDabdabaLookScene SceneOf(const FDabdabaLookBookmarkRow& Row)
	{
		FDabdabaLookScene Out;
		Out.LatitudeDeg = Row.Latitude;
		Out.LongitudeDeg = Row.Longitude;
		Out.Month = Row.Month;
		Out.Hour = Row.Hour;
		Out.Rain = Row.Rain;
		Out.Haze = Row.Haze;
		Out.Wet = Row.Wet;
		Out.Era = Row.Era.IsEmpty() ? FName() : FName(*Row.Era);
		return Out;
	}

	void ShowTag(UWorld* World, FName Tag, bool bShow)
	{
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (It->ActorHasTag(Tag))
			{
				It->SetActorHiddenInGame(!bShow);
			}
		}
	}
}

bool UDabdabaLookCaptureSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if UE_BUILD_SHIPPING
	return false;
#else
	return Super::ShouldCreateSubsystem(Outer) && !IsRunningCommandlet() && FParse::Param(FCommandLine::Get(), TEXT("LookCapture"));
#endif
}

void UDabdabaLookCaptureSubsystem::Deinitialize()
{
	bFinished = true;
	Super::Deinitialize();
}

TStatId UDabdabaLookCaptureSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDabdabaLookCaptureSubsystem, STATGROUP_Tickables);
}

UWorld* UDabdabaLookCaptureSubsystem::GetTickableGameObjectWorld() const
{
	return GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
}

FString UDabdabaLookCaptureSubsystem::OutputDir(const FString& Tier)
{
	return FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("LookCapture"), Tier.ToLower()));
}

TArray<FDabdabaLookShot> UDabdabaLookCaptureSubsystem::PlanShots(const TArray<const FDabdabaLookBookmarkRow*>& Bookmarks, const TArray<const FDabdabaLookPresetRow*>& Presets,
	const TArray<FString>& Only, bool bAllPresets)
{
	TArray<FDabdabaLookShot> Out;
	for (const FDabdabaLookBookmarkRow* Row : Bookmarks)
	{
		if (Only.Num() > 0 && !Only.Contains(Row->Id))
		{
			continue;
		}
		FDabdabaLookShot Shot;
		Shot.File = Row->Id;
		Shot.Map = Row->Map;
		Shot.CameraTag = FName(*(TEXT("LookShot.") + Row->Id));
		Shot.Scene = DabdabaLookCapturePrivate::SceneOf(*Row);
		Shot.bToday = Row->Era.IsEmpty();
		Shot.bHistoryMap = Row->Map.StartsWith(TEXT("/Game/Maps/History/"));
		Out.Add(Shot);
		for (int32 Index = 0; bAllPresets && Index < Presets.Num(); ++Index)
		{
			FDabdabaLookShot Other = Shot;
			Other.File = Row->Id + TEXT("@") + Presets[Index]->Id;
			Other.Scene.Era = FName();
			Other.Scene.Hour = Presets[Index]->SampleHour;
			Other.Scene.Month = Presets[Index]->SampleMonth;
			Other.Scene.Rain = Presets[Index]->SampleRain;
			Other.Scene.Haze = Presets[Index]->SampleHaze;
			Other.Scene.Wet = Presets[Index]->SampleRain;
			Out.Add(Other);
		}
	}
	// One map at a time: opening the city takes longer than all its pictures.
	Out.StableSort([](const FDabdabaLookShot& A, const FDabdabaLookShot& B) { return A.Map < B.Map; });
	return Out;
}

void UDabdabaLookCaptureSubsystem::Tick(float)
{
	const double Now = FPlatformTime::Seconds();
	UWorld* World = GetTickableGameObjectWorld();
	if (!World || !World->HasBegunPlay())
	{
		return;
	}
	switch (Step)
	{
	case EStep::Plan:
		Plan();
		break;
	case EStep::OpenMap:
		OpenMap();
		break;
	case EStep::Stream:
		Stream();
		break;
	case EStep::Settle:
		if (Now - StepStarted >= DabdabaLookCapturePrivate::SettleSeconds)
		{
			Save();
		}
		break;
	case EStep::Save:
		if (IFileManager::Get().FileSize(*FPaths::Combine(Folder, Shots[Index].File + TEXT(".png"))) > 0)
		{
			Next(true);
		}
		else if (Now - StepStarted > DabdabaLookCapturePrivate::SaveSecondsMax)
		{
			Next(false);
		}
		break;
	}
}

void UDabdabaLookCaptureSubsystem::Plan()
{
	const UDabdabaContentSubsystem* Content = GetGameInstance()->GetSubsystem<UDabdabaContentSubsystem>();
	const UDabdabaGraphicsTierSubsystem* Tier = GetGameInstance()->GetSubsystem<UDabdabaGraphicsTierSubsystem>();
	TArray<FString> Only;
	FString Wanted;
	if (FParse::Value(FCommandLine::Get(), TEXT("LookShots="), Wanted, false))
	{
		Wanted.ParseIntoArray(Only, TEXT(","));
	}
	Folder = OutputDir(Tier ? StaticEnum<EDabdabaGraphicsTier>()->GetNameStringByValue(static_cast<int64>(Tier->GetTier())) : TEXT("standard"));
	if (Content)
	{
		Shots = PlanShots(Content->GetAllRows<FDabdabaLookBookmarkRow>(DabdabaLookTables::Bookmarks), Content->GetAllRows<FDabdabaLookPresetRow>(DabdabaLookTables::Presets),
			Only, FParse::Param(FCommandLine::Get(), TEXT("LookAllPresets")));
	}
	if (Shots.Num() == 0)
	{
		UE_LOG(LogDabdabaLook, Error, TEXT("LookCapture: no shots to take"));
		++Missing;
		Finish();
		return;
	}
	Step = EStep::OpenMap;
}

void UDabdabaLookCaptureSubsystem::OpenMap()
{
	UWorld* World = GetTickableGameObjectWorld();
	const FDabdabaLookShot& Shot = Shots[Index];
	if (World->GetOutermost()->GetName() != Shot.Map)
	{
		if (!FPackageName::DoesPackageExist(Shot.Map))
		{
			UE_LOG(LogDabdabaLook, Error, TEXT("LookCapture: %s needs the map %s, which does not exist"), *Shot.File, *Shot.Map);
			Next(false);
			return;
		}
		if (StepStarted == 0.0)
		{
			StepStarted = FPlatformTime::Seconds();
			// The plain game mode: no sign-in, no server, no interface.
			UGameplayStatics::OpenLevel(World, FName(*Shot.Map), true, TEXT("game=/Script/Engine.GameModeBase"));
		}
		return;
	}
	ACameraActor* Camera = nullptr;
	for (TActorIterator<ACameraActor> It(World); It; ++It)
	{
		if (It->ActorHasTag(Shot.CameraTag))
		{
			Camera = *It;
			break;
		}
	}
	APlayerController* Player = World->GetFirstPlayerController();
	if (!Camera || !Player)
	{
		UE_LOG(LogDabdabaLook, Error, TEXT("LookCapture: no camera with the tag %s in %s"), *Shot.CameraTag.ToString(), *Shot.Map);
		Next(false);
		return;
	}
	Player->SetViewTarget(Camera);
	if (Player->MyHUD)
	{
		Player->MyHUD->bShowHUD = false;
	}
	if (APawn* Pawn = Player->GetPawn())
	{
		Pawn->SetActorHiddenInGame(true);
		Pawn->SetActorEnableCollision(false);
		Pawn->SetActorLocation(Camera->GetActorLocation());
	}
	if (Shot.bHistoryMap)
	{
		DabdabaLookCapturePrivate::ShowTag(World, DabdabaHistoryTags::Period, !Shot.bToday);
		DabdabaLookCapturePrivate::ShowTag(World, DabdabaHistoryTags::Today, Shot.bToday);
	}
	if (UDabdabaLookSubsystem* Look = UDabdabaLookSubsystem::Get(World))
	{
		Look->SetScene(Shot.Scene);
	}
	Step = EStep::Stream;
	StepStarted = FPlatformTime::Seconds();
}

void UDabdabaLookCaptureSubsystem::Stream()
{
	const double Waited = FPlatformTime::Seconds() - StepStarted;
	if (Waited < DabdabaLookCapturePrivate::StreamSecondsMin)
	{
		return;
	}
	UWorldPartitionSubsystem* Partition = GetTickableGameObjectWorld()->GetSubsystem<UWorldPartitionSubsystem>();
	if (Partition && !Partition->IsAllStreamingCompleted() && Waited < DabdabaLookCapturePrivate::StreamSecondsMax)
	{
		return;
	}
	Step = EStep::Settle;
	StepStarted = FPlatformTime::Seconds();
}

void UDabdabaLookCaptureSubsystem::Save()
{
	const FString File = FPaths::Combine(Folder, Shots[Index].File + TEXT(".png"));
	IFileManager::Get().MakeDirectory(*Folder, true);
	// An old picture must not pass for a new one.
	IFileManager::Get().Delete(*File, false, true, true);
	FScreenshotRequest::RequestScreenshot(File, false, false);
	Step = EStep::Save;
	StepStarted = FPlatformTime::Seconds();
}

void UDabdabaLookCaptureSubsystem::Next(bool bTaken)
{
	Missing += bTaken ? 0 : 1;
	UE_LOG(LogDabdabaLook, Display, TEXT("LookCapture: %d of %d, %s %s"), Index + 1, Shots.Num(), *Shots[Index].File, bTaken ? TEXT("saved") : TEXT("MISSING"));
	++Index;
	Step = EStep::OpenMap;
	StepStarted = 0.0;
	if (Index >= Shots.Num())
	{
		Finish();
	}
}

void UDabdabaLookCaptureSubsystem::Finish()
{
	bFinished = true;
	UE_LOG(LogDabdabaLook, Display, TEXT("LookCapture: finished in %s, %d missing"), *Folder, Missing);
	FPlatformMisc::RequestExitWithStatus(false, Missing > 0 ? 1 : 0);
}
