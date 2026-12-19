// Copyright DABDABA. All rights reserved.

#include "Core/DabdabaSettings.h"

#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

UDabdabaSettings::UDabdabaSettings()
{
	FrontEndMap = FSoftObjectPath(TEXT("/Game/Maps/Frontend/Frontend.Frontend"));
	CityMap = FSoftObjectPath(TEXT("/Game/Maps/Mumbai/Mumbai_WP.Mumbai_WP"));
}

FString UDabdabaSettings::ResolveNakamaUrl() const
{
	FString FromCommandLine;
	if (FParse::Value(FCommandLine::Get(), TEXT("NakamaUrl="), FromCommandLine) && !FromCommandLine.IsEmpty())
	{
		return FromCommandLine;
	}
	const FString FromEnvironment = FPlatformMisc::GetEnvironmentVariable(TEXT("DABDABA_NAKAMA_URL"));
	return FromEnvironment.IsEmpty() ? NakamaUrl : FromEnvironment;
}
