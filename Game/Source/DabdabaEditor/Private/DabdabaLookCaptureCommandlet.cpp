// Copyright DABDABA. All rights reserved.

#include "DabdabaLookCaptureCommandlet.h"

#include "DabdabaEditorModule.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

namespace DabdabaLookCaptureCommandletPrivate
{
	/** Twelve pictures take about ten minutes; every preset of every shot takes an hour. */
	constexpr double TierSecondsMax = 2.0 * 60.0 * 60.0;
}

UDabdabaLookCaptureCommandlet::UDabdabaLookCaptureCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
	ShowErrorCount = true;
}

FString UDabdabaLookCaptureCommandlet::GameArguments(const FString& Project, const FString& Tier, const FString& Shots, bool bAllPresets)
{
	// 20:9, like most phones, at the height each tier draws (docs/02_Technical_design.md).
	const int32 Height = Tier == TEXT("Standard") ? 720 : (Tier == TEXT("High") ? 900 : (Tier == TEXT("Ultra") ? 1080 : 0));
	if (Height == 0)
	{
		return FString();
	}
	return FString::Printf(TEXT("\"%s\" /Game/Maps/Frontend/Transition?game=/Script/Engine.GameModeBase -game -LookCapture -LookTier=%s -featureleveles31 -vulkan -windowed -ResX=%d -ResY=%d -ForceRes -unattended -nosound -nosplash%s%s"),
		*Project, *Tier, Height * 20 / 9, Height, Shots.IsEmpty() ? TEXT("") : *(TEXT(" -LookShots=") + Shots), bAllPresets ? TEXT(" -LookAllPresets") : TEXT(""));
}

int32 UDabdabaLookCaptureCommandlet::Main(const FString& Params)
{
	FString TierList = TEXT("Standard,High,Ultra");
	FParse::Value(*Params, TEXT("Tiers="), TierList, false);
	FString Shots;
	FParse::Value(*Params, TEXT("Shots="), Shots, false);
	const bool bAllPresets = FParse::Param(*Params, TEXT("AllPresets"));
	TArray<FString> Tiers;
	TierList.ParseIntoArray(Tiers, TEXT(","));

	int32 Failed = Tiers.Num() == 0 ? 1 : 0;
	for (const FString& Tier : Tiers)
	{
		const FString Arguments = GameArguments(FPaths::ConvertRelativePathToFull(FPaths::GetProjectFilePath()), Tier, Shots, bAllPresets);
		if (Arguments.IsEmpty())
		{
			UE_LOG(LogDabdabaEditor, Error, TEXT("LookCapture: unknown tier '%s' (use Standard, High, Ultra)"), *Tier);
			return 2;
		}
		UE_LOG(LogDabdabaEditor, Display, TEXT("LookCapture: %s"), *Arguments);
		// One at a time: two games would share the graphics card and stream slowly.
		FProcHandle Game = FPlatformProcess::CreateProc(FPlatformProcess::ExecutablePath(), *Arguments, true, false, false, nullptr, 0, nullptr, nullptr);
		if (!Game.IsValid())
		{
			UE_LOG(LogDabdabaEditor, Error, TEXT("LookCapture: could not start the game"));
			return 1;
		}
		const double Started = FPlatformTime::Seconds();
		while (FPlatformProcess::IsProcRunning(Game) && FPlatformTime::Seconds() - Started < DabdabaLookCaptureCommandletPrivate::TierSecondsMax)
		{
			FPlatformProcess::Sleep(1.f);
		}
		int32 Code = -1;
		if (FPlatformProcess::IsProcRunning(Game))
		{
			FPlatformProcess::TerminateProc(Game, true);
		}
		else
		{
			FPlatformProcess::GetProcReturnCode(Game, &Code);
		}
		FPlatformProcess::CloseProc(Game);
		if (Code != 0)
		{
			UE_LOG(LogDabdabaEditor, Error, TEXT("LookCapture: pictures are missing on %s. The game's log names them."), *Tier);
			++Failed;
		}
	}
	return Failed > 0 ? 1 : 0;
}
