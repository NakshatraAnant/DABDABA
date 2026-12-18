// Copyright [Working title]. All rights reserved.

#include "Platform/BharatRemoteConfigSubsystem.h"

#include "Core/BharatContentSubsystem.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/GameInstance.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/FileHelper.h"
#include "Platform/BharatPlatformBridgeAccess.h"
#include "Platform/BharatPlatformTypes.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

void UBharatRemoteConfigSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Collection.InitializeDependency<UBharatContentSubsystem>();
	Super::Initialize(Collection);

	if (IsRunningDedicatedServer() || !GetBharatPlatformBridge())
	{
		LoadServerFile();
	}
	Refresh();
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UBharatRemoteConfigSubsystem::Tick), 60.f);

#if BHARAT_WITH_DEBUG_COMMANDS
	DebugCommand = IConsoleManager::Get().RegisterConsoleCommand(TEXT("Bharat.Platform.RemoteConfig"),
		TEXT("Bharat.Platform.RemoteConfig [key value] - lists values, or sets one locally for testing"),
		FConsoleCommandWithArgsDelegate::CreateWeakLambda(this, [this](const TArray<FString>& Args)
		{
			if (Args.Num() >= 2)
			{
				ApplyValues({{Args[0], FString::Join(TArrayView<const FString>(Args).Slice(1, Args.Num() - 1), TEXT(" "))}}, false);
			}
			for (const TPair<FName, FString>& Pair : Values)
			{
				UE_LOG(LogBharatPlatform, Display, TEXT("%s = %s"), *Pair.Key.ToString(), *Pair.Value);
			}
		}), ECVF_Default);
#endif
}

void UBharatRemoteConfigSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
#if BHARAT_WITH_DEBUG_COMMANDS
	if (DebugCommand)
	{
		IConsoleManager::Get().UnregisterConsoleObject(DebugCommand);
		DebugCommand = nullptr;
	}
#endif
	Super::Deinitialize();
}

void UBharatRemoteConfigSubsystem::LoadServerFile()
{
	const FString Path = FPlatformMisc::GetEnvironmentVariable(TEXT("BHARAT_REMOTE_CONFIG_FILE"));
	FString Text;
	if (Path.IsEmpty() || !FFileHelper::LoadFileToString(Text, *Path))
	{
		return;
	}
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		UE_LOG(LogBharatPlatform, Error, TEXT("BHARAT_REMOTE_CONFIG_FILE %s is not a JSON object"), *Path);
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

void UBharatRemoteConfigSubsystem::Refresh()
{
	NextFetchAt = FPlatformTime::Seconds() + UBharatPlatformSettings::Get()->RemoteConfigRefreshSeconds;
#if BHARAT_HAS_PLATFORM_BRIDGE
	if (IBharatPlatformBridge* Bridge = GetBharatPlatformBridge())
	{
		Bridge->FetchRemoteConfig(UBharatPlatformSettings::Get()->RemoteConfigRefreshSeconds, FBharatRemoteConfigFetched::CreateWeakLambda(this,
			[this](bool bOk, const TMap<FString, FString>& Fetched)
			{
				if (bOk)
				{
					ApplyValues(Fetched, true);
				}
				else
				{
					UE_LOG(LogBharatPlatform, Warning, TEXT("Remote config fetch failed; keeping %d cached values"), Values.Num());
				}
			}));
	}
#endif
}

bool UBharatRemoteConfigSubsystem::Tick(float)
{
	if (FPlatformTime::Seconds() >= NextFetchAt && !IsRunningDedicatedServer())
	{
		Refresh();
	}
	return true;
}

void UBharatRemoteConfigSubsystem::ApplyValues(const TMap<FString, FString>& NewValues, bool bReplaceAll)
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
		if (UBharatContentSubsystem* Content = GetGameInstance()->GetSubsystem<UBharatContentSubsystem>())
		{
			const int32 Applied = Content->ApplyOverridesJson(*Overrides);
			UE_LOG(LogBharatPlatform, Log, TEXT("Remote config: %d content overrides applied"), Applied);
		}
	}
	OnRemoteConfigUpdated.Broadcast();
}

int32 UBharatRemoteConfigSubsystem::GetInt(FName Key, int32 Default) const
{
	const FString* Value = Values.Find(Key);
	return (Value && Value->IsNumeric()) ? FCString::Atoi(**Value) : Default;
}

float UBharatRemoteConfigSubsystem::GetFloat(FName Key, float Default) const
{
	const FString* Value = Values.Find(Key);
	return (Value && Value->IsNumeric()) ? FCString::Atof(**Value) : Default;
}

bool UBharatRemoteConfigSubsystem::GetBool(FName Key, bool Default) const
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

FString UBharatRemoteConfigSubsystem::GetString(FName Key, const FString& Default) const
{
	const FString* Value = Values.Find(Key);
	return Value ? *Value : Default;
}
