// Copyright DABDABA. All rights reserved.
//
// Desktop and editor implementation: logs every call so analytics and crash breadcrumbs can be checked in the
// output log, reads remote config from a local JSON file, and (in non-Shipping builds, with -DabdabaFakeAds) simulates
// a rewarded ad so the store flow can be tested without a phone.

#pragma once

#include "DabdabaPlatformBridge.h"

class FDabdabaPlatformBridgeDesktop final : public IDabdabaPlatformBridge
{
public:
	virtual FString GetPlatformName() const override { return TEXT("Desktop"); }
	virtual bool HasRealServices() const override { return false; }

	virtual void SetAnalyticsCollectionEnabled(bool bEnabled) override;
	virtual void SetConsentMode(bool bAnalyticsStorage, bool bAdPersonalisation) override;
	virtual void LogEvent(const FString& Name, const TMap<FString, FString>& Params) override;
	virtual void SetUserProperty(const FString& Name, const FString& Value) override;
	virtual void SetUserId(const FString& UserId) override;

	virtual void SetCrashCollectionEnabled(bool bEnabled) override;
	virtual void CrashLog(const FString& Message) override;
	virtual void SetCrashKey(const FString& Key, const FString& Value) override;
	virtual void RecordNonFatal(const FString& Domain, const FString& Message) override;

	virtual void FetchRemoteConfig(int32 MinimumFetchIntervalSeconds, FDabdabaRemoteConfigFetched OnFetched) override;
	virtual void RequestIntegrityToken(const FString& Nonce, int64 CloudProjectNumber, FDabdabaIntegrityTokenResult OnResult) override;
	virtual void RequestAgeSignals(FDabdabaAgeSignalsResult OnResult) override;

	virtual void InitialiseAds(bool bPersonalisedAds, const FString& MaxContentRating) override;
	virtual void LoadRewardedAd(const FString& AdUnitId, FDabdabaAdLoaded OnLoaded) override;
	virtual bool IsRewardedAdReady(const FString& AdUnitId) const override;
	virtual void ShowRewardedAd(const FString& AdUnitId, FDabdabaAdFinished OnFinished) override;

	virtual void SetPushEnabled(bool bEnabled, const TArray<FString>& Topics) override;

	/** Path of the local remote-config file: -DabdabaRemoteConfig=<path> or Saved/DabdabaRemoteConfig.json. */
	static FString GetLocalRemoteConfigPath();

private:
	static bool FakeAdsEnabled();

	bool bAnalyticsEnabled = false;
	bool bCrashEnabled = false;
	TSet<FString> LoadedAdUnits;
};
