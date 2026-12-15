// Copyright [Working title]. All rights reserved.

#include "Core/BharatSettings.h"

#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

UBharatSettings::UBharatSettings()
{
	FrontEndMap = FSoftObjectPath(TEXT("/Game/Maps/Frontend/Frontend.Frontend"));
	CityMap = FSoftObjectPath(TEXT("/Game/Maps/Mumbai/Mumbai_WP.Mumbai_WP"));
}

FString UBharatSettings::ResolveNakamaUrl() const
{
	FString FromCommandLine;
	if (FParse::Value(FCommandLine::Get(), TEXT("NakamaUrl="), FromCommandLine) && !FromCommandLine.IsEmpty())
	{
		return FromCommandLine;
	}
	const FString FromEnvironment = FPlatformMisc::GetEnvironmentVariable(TEXT("BHARAT_NAKAMA_URL"));
	return FromEnvironment.IsEmpty() ? NakamaUrl : FromEnvironment;
}
