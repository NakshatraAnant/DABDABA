// Copyright DABDABA. All rights reserved.
//
// The one surface the game uses for Android platform services. The game module never calls JNI or Firebase directly:
// Platform/ subsystems call this interface, which is implemented by JNI on Android and by a logging implementation on
// desktop and in the editor (DECISIONS.md D-041). Every callback is delivered on the game thread.

#pragma once

#include "CoreMinimal.h"

/** What Google Play's age signals say about the signed-in user (DECISIONS.md D-035). */
enum class EDabdabaPlatformAgeStatus : uint8
{
	/** No signal (desktop, API unavailable, user not in a supported region). Voice stays off. */
	Unknown,
	/** Age verified by Google; AgeLower/AgeUpper hold the verified range. */
	Verified,
	/** Supervised account (parent-managed); AgeLower/AgeUpper hold the declared range. */
	Supervised,
	/** The API returned an error. Treated like Unknown. */
	Error
};

DECLARE_DELEGATE_TwoParams(FDabdabaRemoteConfigFetched, bool /*bSuccess*/, const TMap<FString, FString>& /*Values*/);
DECLARE_DELEGATE_ThreeParams(FDabdabaIntegrityTokenResult, bool /*bSuccess*/, const FString& /*Token*/, const FString& /*Error*/);
DECLARE_DELEGATE_ThreeParams(FDabdabaAgeSignalsResult, EDabdabaPlatformAgeStatus /*Status*/, int32 /*AgeLower*/, int32 /*AgeUpper*/);
DECLARE_DELEGATE_TwoParams(FDabdabaAdLoaded, bool /*bSuccess*/, const FString& /*Error*/);
DECLARE_DELEGATE_ThreeParams(FDabdabaAdFinished, bool /*bRewarded*/, const FString& /*ImpressionId*/, const FString& /*Error*/);

class DABDABAPLATFORM_API IDabdabaPlatformBridge
{
public:
	virtual ~IDabdabaPlatformBridge() = default;

	/** "Android" or "Desktop". */
	virtual FString GetPlatformName() const = 0;

	/** True when real platform services are behind this bridge (Android with Google Play services). */
	virtual bool HasRealServices() const = 0;

	// Firebase Analytics. Collection is off until the player consents (DPDP Act consent, docs/02 legal checklist).
	virtual void SetAnalyticsCollectionEnabled(bool bEnabled) = 0;
	/** Google consent mode: analytics storage and ad personalisation signals. */
	virtual void SetConsentMode(bool bAnalyticsStorage, bool bAdPersonalisation) = 0;
	virtual void LogEvent(const FString& Name, const TMap<FString, FString>& Params) = 0;
	virtual void SetUserProperty(const FString& Name, const FString& Value) = 0;
	virtual void SetUserId(const FString& UserId) = 0;

	// Crashlytics. Collection is off until the player consents to crash reports.
	virtual void SetCrashCollectionEnabled(bool bEnabled) = 0;
	virtual void CrashLog(const FString& Message) = 0;
	virtual void SetCrashKey(const FString& Key, const FString& Value) = 0;
	virtual void RecordNonFatal(const FString& Domain, const FString& Message) = 0;

	// Firebase Remote Config.
	virtual void FetchRemoteConfig(int32 MinimumFetchIntervalSeconds, FDabdabaRemoteConfigFetched OnFetched) = 0;

	// Play Integrity (classic request with a server nonce, checked by the backend at login).
	virtual void RequestIntegrityToken(const FString& Nonce, int64 CloudProjectNumber, FDabdabaIntegrityTokenResult OnResult) = 0;

	// Play Age Signals.
	virtual void RequestAgeSignals(FDabdabaAgeSignalsResult OnResult) = 0;

	// Google Mobile Ads, rewarded format only (no banners, never forced: docs/01 "Monetization design").
	/** MaxContentRating is "G", "PG", "T" or "MA"; ads must not be much more mature than the game. */
	virtual void InitialiseAds(bool bPersonalisedAds, const FString& MaxContentRating) = 0;
	virtual void LoadRewardedAd(const FString& AdUnitId, FDabdabaAdLoaded OnLoaded) = 0;
	virtual bool IsRewardedAdReady(const FString& AdUnitId) const = 0;
	virtual void ShowRewardedAd(const FString& AdUnitId, FDabdabaAdFinished OnFinished) = 0;

	// Firebase Cloud Messaging, only for players who opted in.
	virtual void SetPushEnabled(bool bEnabled, const TArray<FString>& Topics) = 0;
};
