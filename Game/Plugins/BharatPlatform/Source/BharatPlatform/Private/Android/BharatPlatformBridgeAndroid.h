// Copyright [Working title]. All rights reserved.
//
// Android implementation: calls the Java methods that BharatPlatform_UPL.xml adds to GameActivity, and receives their
// asynchronous results through JNI native methods. Results are marshalled to the game thread before any delegate runs.

#pragma once

#include "BharatPlatformBridge.h"

#if BHARAT_PLATFORM_ANDROID

#include "HAL/CriticalSection.h"

class FBharatPlatformBridgeAndroid final : public IBharatPlatformBridge
{
public:
	FBharatPlatformBridgeAndroid();
	virtual ~FBharatPlatformBridgeAndroid() override;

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

	virtual void FetchRemoteConfig(int32 MinimumFetchIntervalSeconds, FBharatRemoteConfigFetched OnFetched) override;
	virtual void RequestIntegrityToken(const FString& Nonce, int64 CloudProjectNumber, FBharatIntegrityTokenResult OnResult) override;
	virtual void RequestAgeSignals(FBharatAgeSignalsResult OnResult) override;

	virtual void InitialiseAds(bool bPersonalisedAds, const FString& MaxContentRating) override;
	virtual void LoadRewardedAd(const FString& AdUnitId, FBharatAdLoaded OnLoaded) override;
	virtual bool IsRewardedAdReady(const FString& AdUnitId) const override;
	virtual void ShowRewardedAd(const FString& AdUnitId, FBharatAdFinished OnFinished) override;

	virtual void SetPushEnabled(bool bEnabled, const TArray<FString>& Topics) override;

	// Called from the JNI natives (any thread).
	void HandleRemoteConfig(int32 RequestId, bool bOk, TMap<FString, FString>&& Values);
	void HandleIntegrity(int32 RequestId, bool bOk, FString&& Token, FString&& Error);
	void HandleAgeSignals(int32 RequestId, int32 Status, int32 AgeLower, int32 AgeUpper);
	void HandleAdLoaded(int32 RequestId, bool bOk, FString&& Error);
	void HandleAdFinished(int32 RequestId, bool bRewarded, FString&& ImpressionId, FString&& Error);

	static FBharatPlatformBridgeAndroid* Get();

private:
	int32 NextRequestId();

	mutable FCriticalSection Lock;
	int32 RequestCounter = 0;
	TMap<int32, FBharatRemoteConfigFetched> PendingRemoteConfig;
	TMap<int32, FBharatIntegrityTokenResult> PendingIntegrity;
	TMap<int32, FBharatAgeSignalsResult> PendingAgeSignals;
	TMap<int32, FBharatAdLoaded> PendingAdLoads;
	TMap<int32, FBharatAdFinished> PendingAdShows;
};

#endif // BHARAT_PLATFORM_ANDROID
