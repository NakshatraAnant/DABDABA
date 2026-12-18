// Copyright [Working title]. All rights reserved.

#include "Platform/BharatAnalyticsSubsystem.h"

#include "Engine/GameInstance.h"
#include "HAL/IConsoleManager.h"
#include "Platform/BharatConsentSubsystem.h"
#include "Platform/BharatPlatformBridgeAccess.h"

void UBharatAnalyticsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Collection.InitializeDependency<UBharatConsentSubsystem>();
	Super::Initialize(Collection);
#if BHARAT_WITH_DEBUG_COMMANDS
	DebugCommand = IConsoleManager::Get().RegisterConsoleCommand(TEXT("Bharat.Platform.Analytics.Event"),
		TEXT("Logs a test analytics event: Bharat.Platform.Analytics.Event <name> [key=value ...]"),
		FConsoleCommandWithArgsDelegate::CreateWeakLambda(this, [this](const TArray<FString>& Args)
		{
			if (Args.Num() == 0)
			{
				UE_LOG(LogBharatPlatform, Display, TEXT("Analytics collecting=%d accepted=%d"), IsCollecting(), AcceptedEvents);
				return;
			}
			TMap<FString, FString> Params;
			for (int32 Index = 1; Index < Args.Num(); ++Index)
			{
				FString Key;
				FString Value;
				if (Args[Index].Split(TEXT("="), &Key, &Value))
				{
					Params.Add(Key, Value);
				}
			}
			LogEvent(FName(*Args[0]), Params);
		}), ECVF_Default);
#endif
}

void UBharatAnalyticsSubsystem::Deinitialize()
{
#if BHARAT_WITH_DEBUG_COMMANDS
	if (DebugCommand)
	{
		IConsoleManager::Get().UnregisterConsoleObject(DebugCommand);
		DebugCommand = nullptr;
	}
#endif
	Super::Deinitialize();
}

bool UBharatAnalyticsSubsystem::IsCollecting() const
{
	const UBharatConsentSubsystem* Consent = GetGameInstance() ? GetGameInstance()->GetSubsystem<UBharatConsentSubsystem>() : nullptr;
	return Consent && !Consent->NeedsConsent() && Consent->GetConsent().bAnalytics;
}

FString UBharatAnalyticsSubsystem::SanitiseName(const FString& Name)
{
	FString Out;
	for (const TCHAR C : Name)
	{
		if (FChar::IsAlnum(C) && C < 128)
		{
			Out.AppendChar(C);
		}
		else if (C == TEXT('_') || C == TEXT(' ') || C == TEXT('.') || C == TEXT('-'))
		{
			Out.AppendChar(TEXT('_'));
		}
	}
	while (!Out.IsEmpty() && !FChar::IsAlpha(Out[0]))
	{
		Out.RemoveAt(0);
	}
	// "firebase_", "google_" and "ga_" prefixes are reserved.
	if (Out.StartsWith(TEXT("firebase_")) || Out.StartsWith(TEXT("google_")) || Out.StartsWith(TEXT("ga_")))
	{
		Out = TEXT("b_") + Out;
	}
	return Out.Left(40);
}

FString UBharatAnalyticsSubsystem::SanitiseValue(const FString& Value)
{
	return Value.Left(100);
}

void UBharatAnalyticsSubsystem::LogEvent(FName EventName, const TMap<FString, FString>& Params)
{
	if (!IsCollecting())
	{
		return;
	}
	const FString Name = SanitiseName(EventName.ToString());
	if (Name.IsEmpty())
	{
		UE_LOG(LogBharatPlatform, Warning, TEXT("Analytics event name '%s' is unusable"), *EventName.ToString());
		return;
	}
	TMap<FString, FString> Clean;
	for (const TPair<FString, FString>& Pair : Params)
	{
		const FString Key = SanitiseName(Pair.Key);
		if (!Key.IsEmpty() && Clean.Num() < 25)
		{
			Clean.Add(Key, SanitiseValue(Pair.Value));
		}
	}
	++AcceptedEvents;
#if BHARAT_HAS_PLATFORM_BRIDGE
	if (IBharatPlatformBridge* Bridge = GetBharatPlatformBridge())
	{
		Bridge->LogEvent(Name, Clean);
	}
#endif
}
