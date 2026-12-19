// Copyright DABDABA. All rights reserved.

#include "DabdabaPlatformBridgeDesktop.h"

#include "Async/Async.h"
#include "DabdabaPlatformModule.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	/** Callbacks are always delivered on a later game-thread tick, as on Android, so callers never re-enter. */
	template <typename TFunc>
	void DeferToGameThread(TFunc&& Func)
	{
		AsyncTask(ENamedThreads::GameThread, Forward<TFunc>(Func));
	}
}

void FDabdabaPlatformBridgeDesktop::SetAnalyticsCollectionEnabled(bool bEnabled)
{
	bAnalyticsEnabled = bEnabled;
	UE_LOG(LogDabdabaPlatformBridge, Log, TEXT("[Analytics] collection %s"), bEnabled ? TEXT("on") : TEXT("off"));
}

void FDabdabaPlatformBridgeDesktop::SetConsentMode(bool bAnalyticsStorage, bool bAdPersonalisation)
{
	UE_LOG(LogDabdabaPlatformBridge, Log, TEXT("[Analytics] consent analytics_storage=%d ad_personalization=%d"), bAnalyticsStorage, bAdPersonalisation);
}

void FDabdabaPlatformBridgeDesktop::LogEvent(const FString& Name, const TMap<FString, FString>& Params)
{
	if (!bAnalyticsEnabled)
	{
		return;
	}
	TArray<FString> Parts;
	for (const TPair<FString, FString>& Pair : Params)
	{
		Parts.Add(FString::Printf(TEXT("%s=%s"), *Pair.Key, *Pair.Value));
	}
	UE_LOG(LogDabdabaPlatformBridge, Log, TEXT("[Analytics] %s {%s}"), *Name, *FString::Join(Parts, TEXT(", ")));
}

void FDabdabaPlatformBridgeDesktop::SetUserProperty(const FString& Name, const FString& Value)
{
	UE_LOG(LogDabdabaPlatformBridge, Log, TEXT("[Analytics] user property %s=%s"), *Name, *Value);
}

void FDabdabaPlatformBridgeDesktop::SetUserId(const FString& UserId)
{
	UE_LOG(LogDabdabaPlatformBridge, Log, TEXT("[Analytics] user id set (%d chars)"), UserId.Len());
}

void FDabdabaPlatformBridgeDesktop::SetCrashCollectionEnabled(bool bEnabled)
{
	bCrashEnabled = bEnabled;
	UE_LOG(LogDabdabaPlatformBridge, Log, TEXT("[Crashlytics] collection %s"), bEnabled ? TEXT("on") : TEXT("off"));
}

void FDabdabaPlatformBridgeDesktop::CrashLog(const FString& Message)
{
	if (bCrashEnabled)
	{
		UE_LOG(LogDabdabaPlatformBridge, Verbose, TEXT("[Crashlytics] log: %s"), *Message);
	}
}

void FDabdabaPlatformBridgeDesktop::SetCrashKey(const FString& Key, const FString& Value)
{
	if (bCrashEnabled)
	{
		UE_LOG(LogDabdabaPlatformBridge, Log, TEXT("[Crashlytics] key %s=%s"), *Key, *Value);
	}
}

void FDabdabaPlatformBridgeDesktop::RecordNonFatal(const FString& Domain, const FString& Message)
{
	if (bCrashEnabled)
	{
		UE_LOG(LogDabdabaPlatformBridge, Warning, TEXT("[Crashlytics] non-fatal %s: %s"), *Domain, *Message);
	}
}

FString FDabdabaPlatformBridgeDesktop::GetLocalRemoteConfigPath()
{
	FString Path;
	if (FParse::Value(FCommandLine::Get(), TEXT("DabdabaRemoteConfig="), Path))
	{
		return Path;
	}
	return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("DabdabaRemoteConfig.json"));
}

void FDabdabaPlatformBridgeDesktop::FetchRemoteConfig(int32 MinimumFetchIntervalSeconds, FDabdabaRemoteConfigFetched OnFetched)
{
	TMap<FString, FString> Values;
	bool bOk = true;
#if DABDABA_PLATFORM_ALLOW_FAKES
	// A flat JSON object of key -> value lets designers test remote-config changes on desktop.
	const FString Path = GetLocalRemoteConfigPath();
	FString Text;
	if (FFileHelper::LoadFileToString(Text, *Path))
	{
		TSharedPtr<FJsonObject> Root;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
		if (FJsonSerializer::Deserialize(Reader, Root) && Root.IsValid())
		{
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Field : Root->Values)
			{
				FString Value;
				if (Field.Value->Type == EJson::Object || Field.Value->Type == EJson::Array)
				{
					const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Value);
					FJsonSerializer::Serialize(Field.Value, FString(), Writer);
				}
				else
				{
					Value = Field.Value->AsString();
				}
				Values.Add(Field.Key, Value);
			}
			UE_LOG(LogDabdabaPlatformBridge, Log, TEXT("[RemoteConfig] %d values from %s"), Values.Num(), *Path);
		}
		else
		{
			bOk = false;
			UE_LOG(LogDabdabaPlatformBridge, Warning, TEXT("[RemoteConfig] %s is not a JSON object"), *Path);
		}
	}
#endif
	UE_LOG(LogDabdabaPlatformBridge, Verbose, TEXT("[RemoteConfig] fetch (min interval %d s)"), MinimumFetchIntervalSeconds);
	DeferToGameThread([OnFetched, bOk, Values]() { OnFetched.ExecuteIfBound(bOk, Values); });
}

void FDabdabaPlatformBridgeDesktop::RequestIntegrityToken(const FString& Nonce, int64 CloudProjectNumber, FDabdabaIntegrityTokenResult OnResult)
{
	UE_LOG(LogDabdabaPlatformBridge, Log, TEXT("[Integrity] not available on desktop (nonce %d chars, project %lld)"), Nonce.Len(), CloudProjectNumber);
	DeferToGameThread([OnResult]() { OnResult.ExecuteIfBound(false, FString(), TEXT("integrity_unavailable_on_desktop")); });
}

void FDabdabaPlatformBridgeDesktop::RequestAgeSignals(FDabdabaAgeSignalsResult OnResult)
{
	UE_LOG(LogDabdabaPlatformBridge, Log, TEXT("[AgeSignals] not available on desktop: voice stays off"));
	DeferToGameThread([OnResult]() { OnResult.ExecuteIfBound(EDabdabaPlatformAgeStatus::Unknown, 0, 0); });
}

bool FDabdabaPlatformBridgeDesktop::FakeAdsEnabled()
{
#if DABDABA_PLATFORM_ALLOW_FAKES
	return FParse::Param(FCommandLine::Get(), TEXT("DabdabaFakeAds"));
#else
	return false;
#endif
}

void FDabdabaPlatformBridgeDesktop::InitialiseAds(bool bPersonalisedAds, const FString& MaxContentRating)
{
	UE_LOG(LogDabdabaPlatformBridge, Log, TEXT("[Ads] initialise personalised=%d max_rating=%s fake=%d"), bPersonalisedAds, *MaxContentRating, FakeAdsEnabled());
}

void FDabdabaPlatformBridgeDesktop::LoadRewardedAd(const FString& AdUnitId, FDabdabaAdLoaded OnLoaded)
{
	const bool bOk = FakeAdsEnabled();
	if (bOk)
	{
		LoadedAdUnits.Add(AdUnitId);
	}
	DeferToGameThread([OnLoaded, bOk]() { OnLoaded.ExecuteIfBound(bOk, bOk ? FString() : FString(TEXT("ads_unavailable_on_desktop"))); });
}

bool FDabdabaPlatformBridgeDesktop::IsRewardedAdReady(const FString& AdUnitId) const
{
	return LoadedAdUnits.Contains(AdUnitId);
}

void FDabdabaPlatformBridgeDesktop::ShowRewardedAd(const FString& AdUnitId, FDabdabaAdFinished OnFinished)
{
	if (!LoadedAdUnits.Remove(AdUnitId))
	{
		DeferToGameThread([OnFinished]() { OnFinished.ExecuteIfBound(false, FString(), TEXT("ad_not_loaded")); });
		return;
	}
	const FString Impression = FString::Printf(TEXT("desktop-%s"), *FGuid::NewGuid().ToString(EGuidFormats::DigitsLower));
	UE_LOG(LogDabdabaPlatformBridge, Log, TEXT("[Ads] simulated rewarded ad %s"), *Impression);
	DeferToGameThread([OnFinished, Impression]() { OnFinished.ExecuteIfBound(true, Impression, FString()); });
}

void FDabdabaPlatformBridgeDesktop::SetPushEnabled(bool bEnabled, const TArray<FString>& Topics)
{
	UE_LOG(LogDabdabaPlatformBridge, Log, TEXT("[Push] %s topics: %s"), bEnabled ? TEXT("on") : TEXT("off"), *FString::Join(Topics, TEXT(", ")));
}
