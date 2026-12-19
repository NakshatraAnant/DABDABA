// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "DabdabaAdsSubsystem.generated.h"

UENUM(BlueprintType)
enum class EDabdabaAdOutcome : uint8
{
	Rewarded,
	/** The daily cap (5) is reached. */
	DailyCapReached,
	/** No ad could be loaded (offline, no fill, desktop). */
	Unavailable,
	/** The player closed the ad before the reward. */
	Skipped,
	/** The ad played but the backend refused the reward (duplicate impression, cap, not applicable now). */
	RewardRefused
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FDabdabaAdFinishedEvent, FName, RewardId, EDabdabaAdOutcome, Outcome, const FString&, Detail);

UCLASS()
class DABDABA_API UDabdabaAdsSave : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 AdsWatchedOnDay = 0;
	UPROPERTY() int64 IstDay = -1;
};

/**
 * Rewarded ads only: double a shift's tips, skip a jail minute, a free fuel top-up (docs/01 "Monetization design").
 * Never forced, never banners, at most 5 a day (remote config ads.daily_max). The reward is granted by Nakama
 * (ads_claim_reward), which records each impression once (D-034).
 *
 * Off at launch (D-805): needs a build with bIncludeRewardedAds and remote config ads.rewarded_enabled. While off, no
 * ad code runs and no screen mentions ads.
 */
UCLASS()
class DABDABA_API UDabdabaAdsSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/** Only call from a button the player tapped. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Ads")
	void WatchAdForReward(FName RewardId);

	/** Are rewarded ads switched on at all? False at launch. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Ads")
	bool IsEnabled() const;

	/** The rule on its own: both the build and the remote switch must say yes. */
	static bool ComputeEnabled(bool bInBuild, bool bRemoteSwitch) { return bInBuild && bRemoteSwitch; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Ads")
	int32 GetAdsRemainingToday() const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Ads")
	bool IsBusy() const { return bBusy; }

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Ads")
	FDabdabaAdFinishedEvent OnAdFinished;

	static bool IsKnownReward(FName RewardId);

private:
	int32 GetDailyMax() const;
	/** Personalised only with consent and a verified-adult age signal (legal/DATA_INVENTORY.md row 16). */
	bool WantsPersonalisedAds() const;
	void SyncAdPersonalisation();
	void ShowLoaded(FName RewardId, const FString& AdUnit);
	void ClaimReward(FName RewardId, const FString& AdUnit, const FString& ImpressionId);
	void Finish(FName RewardId, EDabdabaAdOutcome Outcome, const FString& Detail);
	void SaveState() const;

	int32 AdsWatchedOnDay = 0;
	int64 IstDay = -1;
	bool bBusy = false;
	bool bAdsInitialised = false;
	bool bPersonalisedApplied = false;
};
