// Copyright DABDABA. All rights reserved.

#include "Platform/DabdabaAnalyticsSubsystem.h"

#include "Engine/GameInstance.h"
#include "HAL/IConsoleManager.h"
#include "Platform/DabdabaConsentSubsystem.h"
#include "Platform/DabdabaPlatformBridgeAccess.h"

void UDabdabaAnalyticsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Collection.InitializeDependency<UDabdabaConsentSubsystem>();
	Super::Initialize(Collection);
#if DABDABA_WITH_DEBUG_COMMANDS
	DebugCommand = IConsoleManager::Get().RegisterConsoleCommand(TEXT("Dabdaba.Platform.Analytics.Event"),
		TEXT("Logs a test analytics event: Dabdaba.Platform.Analytics.Event <name> [key=value ...]"),
		FConsoleCommandWithArgsDelegate::CreateWeakLambda(this, [this](const TArray<FString>& Args)
		{
			if (Args.Num() == 0)
			{
				UE_LOG(LogDabdabaPlatform, Display, TEXT("Analytics collecting=%d accepted=%d"), IsCollecting(), AcceptedEvents);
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

void UDabdabaAnalyticsSubsystem::Deinitialize()
{
#if DABDABA_WITH_DEBUG_COMMANDS
	if (DebugCommand)
	{
		IConsoleManager::Get().UnregisterConsoleObject(DebugCommand);
		DebugCommand = nullptr;
	}
#endif
	Super::Deinitialize();
}

bool UDabdabaAnalyticsSubsystem::IsCollecting() const
{
	const UDabdabaConsentSubsystem* Consent = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDabdabaConsentSubsystem>() : nullptr;
	return Consent && !Consent->NeedsConsent() && Consent->GetConsent().bAnalytics;
}

FString UDabdabaAnalyticsSubsystem::SanitiseName(const FString& Name)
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

FString UDabdabaAnalyticsSubsystem::SanitiseValue(const FString& Value)
{
	return Value.Left(100);
}

void UDabdabaAnalyticsSubsystem::LogEvent(FName EventName, const TMap<FString, FString>& Params)
{
	if (!IsCollecting())
	{
		return;
	}
	const FString Name = SanitiseName(EventName.ToString());
	if (Name.IsEmpty())
	{
		UE_LOG(LogDabdabaPlatform, Warning, TEXT("Analytics event name '%s' is unusable"), *EventName.ToString());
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
#if DABDABA_HAS_PLATFORM_BRIDGE
	if (IDabdabaPlatformBridge* Bridge = GetDabdabaPlatformBridge())
	{
		Bridge->LogEvent(Name, Clean);
	}
#endif
}
