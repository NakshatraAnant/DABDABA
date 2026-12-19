// Copyright DABDABA. All rights reserved.

#include "Platform/DabdabaRemoteConfigSubsystem.h"

#include "Core/DabdabaContentSubsystem.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/GameInstance.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/FileHelper.h"
#include "Platform/DabdabaPlatformBridgeAccess.h"
#include "Platform/DabdabaPlatformTypes.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

void UDabdabaRemoteConfigSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Collection.InitializeDependency<UDabdabaContentSubsystem>();
	Super::Initialize(Collection);

	if (IsRunningDedicatedServer() || !GetDabdabaPlatformBridge())
	{
		LoadServerFile();
	}
	Refresh();
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UDabdabaRemoteConfigSubsystem::Tick), 60.f);

#if DABDABA_WITH_DEBUG_COMMANDS
	DebugCommand = IConsoleManager::Get().RegisterConsoleCommand(TEXT("Dabdaba.Platform.RemoteConfig"),
		TEXT("Dabdaba.Platform.RemoteConfig [key value] - lists values, or sets one locally for testing"),
		FConsoleCommandWithArgsDelegate::CreateWeakLambda(this, [this](const TArray<FString>& Args)
		{
			if (Args.Num() >= 2)
			{
				ApplyValues({{Args[0], FString::Join(TArrayView<const FString>(Args).Slice(1, Args.Num() - 1), TEXT(" "))}}, false);
			}
			for (const TPair<FName, FString>& Pair : Values)
			{
				UE_LOG(LogDabdabaPlatform, Display, TEXT("%s = %s"), *Pair.Key.ToString(), *Pair.Value);
			}
		}), ECVF_Default);
#endif
}

void UDabdabaRemoteConfigSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
#if DABDABA_WITH_DEBUG_COMMANDS
	if (DebugCommand)
	{
		IConsoleManager::Get().UnregisterConsoleObject(DebugCommand);
		DebugCommand = nullptr;
	}
#endif
	Super::Deinitialize();
}

void UDabdabaRemoteConfigSubsystem::LoadServerFile()
{
	const FString Path = FPlatformMisc::GetEnvironmentVariable(TEXT("DABDABA_REMOTE_CONFIG_FILE"));
	FString Text;
	if (Path.IsEmpty() || !FFileHelper::LoadFileToString(Text, *Path))
	{
		return;
	}
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		UE_LOG(LogDabdabaPlatform, Error, TEXT("DABDABA_REMOTE_CONFIG_FILE %s is not a JSON object"), *Path);
		return;
	}
	TMap<FString, FString> Loaded;
	for (const TPair<FString, TSharedPtr<FJsonValue>>& Field : Root->Values)
	{
		FString Value;
		if (Field.Value->Type == EJson::Object || Field.Value->Type == EJson::Array)
		{
			FJsonSerializer::Serialize(Field.Value, FString(), TJsonWriterFactory<>::Create(&Value));
		}
		else
		{
			Value = Field.Value->AsString();
		}
		Loaded.Add(Field.Key, Value);
	}
	ApplyValues(Loaded, true);
}

void UDabdabaRemoteConfigSubsystem::Refresh()
{
	NextFetchAt = FPlatformTime::Seconds() + UDabdabaPlatformSettings::Get()->RemoteConfigRefreshSeconds;
#if DABDABA_HAS_PLATFORM_BRIDGE
	if (IDabdabaPlatformBridge* Bridge = GetDabdabaPlatformBridge())
	{
		Bridge->FetchRemoteConfig(UDabdabaPlatformSettings::Get()->RemoteConfigRefreshSeconds, FDabdabaRemoteConfigFetched::CreateWeakLambda(this,
			[this](bool bOk, const TMap<FString, FString>& Fetched)
			{
				if (bOk)
				{
					ApplyValues(Fetched, true);
				}
				else
				{
					UE_LOG(LogDabdabaPlatform, Warning, TEXT("Remote config fetch failed; keeping %d cached values"), Values.Num());
				}
			}));
	}
#endif
}

bool UDabdabaRemoteConfigSubsystem::Tick(float)
{
	if (FPlatformTime::Seconds() >= NextFetchAt && !IsRunningDedicatedServer())
	{
		Refresh();
	}
	return true;
}

void UDabdabaRemoteConfigSubsystem::ApplyValues(const TMap<FString, FString>& NewValues, bool bReplaceAll)
{
	if (bReplaceAll)
	{
		Values.Reset();
	}
	for (const TPair<FString, FString>& Pair : NewValues)
	{
		Values.Add(FName(*Pair.Key), Pair.Value);
	}
	if (const FString* Overrides = Values.Find(FName(ContentOverridesKey)); Overrides && !Overrides->IsEmpty())
	{
		if (UDabdabaContentSubsystem* Content = GetGameInstance()->GetSubsystem<UDabdabaContentSubsystem>())
		{
			const int32 Applied = Content->ApplyOverridesJson(*Overrides);
			UE_LOG(LogDabdabaPlatform, Log, TEXT("Remote config: %d content overrides applied"), Applied);
		}
	}
	OnRemoteConfigUpdated.Broadcast();
}

int32 UDabdabaRemoteConfigSubsystem::GetInt(FName Key, int32 Default) const
{
	const FString* Value = Values.Find(Key);
	return (Value && Value->IsNumeric()) ? FCString::Atoi(**Value) : Default;
}

float UDabdabaRemoteConfigSubsystem::GetFloat(FName Key, float Default) const
{
	const FString* Value = Values.Find(Key);
	return (Value && Value->IsNumeric()) ? FCString::Atof(**Value) : Default;
}

bool UDabdabaRemoteConfigSubsystem::GetBool(FName Key, bool Default) const
{
	const FString* Value = Values.Find(Key);
	if (!Value)
	{
		return Default;
	}
	if (Value->Equals(TEXT("true"), ESearchCase::IgnoreCase) || *Value == TEXT("1"))
	{
		return true;
	}
	if (Value->Equals(TEXT("false"), ESearchCase::IgnoreCase) || *Value == TEXT("0"))
	{
		return false;
	}
	return Default;
}

FString UDabdabaRemoteConfigSubsystem::GetString(FName Key, const FString& Default) const
{
	const FString* Value = Values.Find(Key);
	return Value ? *Value : Default;
}
