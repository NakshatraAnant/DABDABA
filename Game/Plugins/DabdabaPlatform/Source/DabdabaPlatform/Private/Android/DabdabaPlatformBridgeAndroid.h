// Copyright DABDABA. All rights reserved.
//
// Android implementation: calls the Java methods that DabdabaPlatform_UPL.xml adds to GameActivity, and receives their
// asynchronous results through JNI native methods. Results are marshalled to the game thread before any delegate runs.

#pragma once

#include "DabdabaPlatformBridge.h"

#if DABDABA_PLATFORM_ANDROID

#include "HAL/CriticalSection.h"

class FDabdabaPlatformBridgeAndroid final : public IDabdabaPlatformBridge
{
public:
	FDabdabaPlatformBridgeAndroid();
	virtual ~FDabdabaPlatformBridgeAndroid() override;

	virtual FString GetPlatformName() const override { return TEXT("Android"); }
	virtual bool HasRealServices() const override { return true; }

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

	// Called from the JNI natives (any thread).
	void HandleRemoteConfig(int32 RequestId, bool bOk, TMap<FString, FString>&& Values);
	void HandleIntegrity(int32 RequestId, bool bOk, FString&& Token, FString&& Error);
	void HandleAgeSignals(int32 RequestId, int32 Status, int32 AgeLower, int32 AgeUpper);
	void HandleAdLoaded(int32 RequestId, bool bOk, FString&& Error);
	void HandleAdFinished(int32 RequestId, bool bRewarded, FString&& ImpressionId, FString&& Error);

	static FDabdabaPlatformBridgeAndroid* Get();

private:
	int32 NextRequestId();

	mutable FCriticalSection Lock;
	int32 RequestCounter = 0;
	TMap<int32, FDabdabaRemoteConfigFetched> PendingRemoteConfig;
	TMap<int32, FDabdabaIntegrityTokenResult> PendingIntegrity;
	TMap<int32, FDabdabaAgeSignalsResult> PendingAgeSignals;
	TMap<int32, FDabdabaAdLoaded> PendingAdLoads;
	TMap<int32, FDabdabaAdFinished> PendingAdShows;
};

#endif // DABDABA_PLATFORM_ANDROID
