// Copyright [Working title]. All rights reserved.

#include "Platform/BharatAdsSubsystem.h"

#include "Backend/BharatBackendSubsystem.h"
#include "Backend/BharatBackendTypes.h"
#include "Dom/JsonObject.h"
#include "Economy/BharatEconomySubsystem.h"
#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "Platform/BharatAnalyticsSubsystem.h"
#include "Platform/BharatConsentSubsystem.h"
#include "Platform/BharatIntegritySubsystem.h"
#include "Platform/BharatPlatformBridgeAccess.h"
#include "Platform/BharatPlatformTypes.h"
#include "Platform/BharatRemoteConfigSubsystem.h"
#include "Rules/StoreRules.h"

namespace
{
	const TCHAR* AdsSlot = TEXT("BharatAds");
}

void UBharatAdsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Collection.InitializeDependency<UBharatConsentSubsystem>();
	Collection.InitializeDependency<UBharatIntegritySubsystem>();
	Collection.InitializeDependency<UBharatRemoteConfigSubsystem>();
	Super::Initialize(Collection);
	if (const UBharatAdsSave* Saved = Cast<UBharatAdsSave>(UGameplayStatics::LoadGameFromSlot(AdsSlot, 0)))
	{
		AdsWatchedOnDay = Saved->AdsWatchedOnDay;
		IstDay = Saved->IstDay;
	}
	SyncAdPersonalisation();
}

bool UBharatAdsSubsystem::WantsPersonalisedAds() const
{
	const UBharatConsentSubsystem* Consent = GetGameInstance()->GetSubsystem<UBharatConsentSubsystem>();
	const UBharatIntegritySubsystem* Integrity = GetGameInstance()->GetSubsystem<UBharatIntegritySubsystem>();
	return Consent && !Consent->NeedsConsent() && Consent->GetConsent().bPersonalisedAds
		&& Integrity && Integrity->GetAgeVerification() == EBharatAgeVerification::VerifiedAdult;
}

void UBharatAdsSubsystem::SyncAdPersonalisation()
{
	const bool bPersonalised = WantsPersonalisedAds();
	if (bAdsInitialised && bPersonalised == bPersonalisedApplied)
	{
		return;
	}
#if BHARAT_HAS_PLATFORM_BRIDGE
	if (IBharatPlatformBridge* Bridge = GetBharatPlatformBridge())
	{
		Bridge->InitialiseAds(bPersonalised, UBharatPlatformSettings::Get()->MaxAdContentRating);
		bAdsInitialised = true;
		bPersonalisedApplied = bPersonalised;
	}
#endif
}

bool UBharatAdsSubsystem::IsKnownReward(FName RewardId)
{
	return RewardId == TEXT("double_tips") || RewardId == TEXT("skip_jail_minute") || RewardId == TEXT("fuel_topup");
}

int32 UBharatAdsSubsystem::GetDailyMax() const
{
	const UBharatRemoteConfigSubsystem* Config = GetGameInstance()->GetSubsystem<UBharatRemoteConfigSubsystem>();
	// store.json rewarded_ads.daily_max; the store rule caps it at 5 whatever remote config says.
	return FMath::Clamp(Config ? Config->GetInt(TEXT("ads.daily_max"), 5) : 5, 0, 5);
}

int32 UBharatAdsSubsystem::GetAdsRemainingToday() const
{
	bharat::rules::FAdState State;
	State.AdsWatchedOnDay = AdsWatchedOnDay;
	State.IstDay = IstDay;
	return bharat::rules::RewardedAdsRemaining(State, FDateTime::UtcNow().ToUnixTimestamp(), GetDailyMax());
}

void UBharatAdsSubsystem::WatchAdForReward(FName RewardId)
{
	if (bBusy || !IsKnownReward(RewardId))
	{
		return;
	}
	bharat::rules::FAdState State;
	State.AdsWatchedOnDay = AdsWatchedOnDay;
	State.IstDay = IstDay;
	if (!bharat::rules::CanShowRewardedAd(State, FDateTime::UtcNow().ToUnixTimestamp(), GetDailyMax(), /*bPlayerInitiated*/ true))
	{
		Finish(RewardId, EBharatAdOutcome::DailyCapReached, FString());
		return;
	}
	bBusy = true;
	SyncAdPersonalisation();
	const FString AdUnit = UBharatPlatformSettings::Get()->RewardedAdUnitId;
#if BHARAT_HAS_PLATFORM_BRIDGE
	if (IBharatPlatformBridge* Bridge = GetBharatPlatformBridge())
	{
		if (Bridge->IsRewardedAdReady(AdUnit))
		{
			ShowLoaded(RewardId, AdUnit);
			return;
		}
		Bridge->LoadRewardedAd(AdUnit, FBharatAdLoaded::CreateWeakLambda(this, [this, RewardId, AdUnit](bool bOk, const FString& Error)
		{
			if (bOk)
			{
				ShowLoaded(RewardId, AdUnit);
			}
			else
			{
				Finish(RewardId, EBharatAdOutcome::Unavailable, Error);
			}
		}));
		return;
	}
#endif
	Finish(RewardId, EBharatAdOutcome::Unavailable, TEXT("no_platform"));
}

void UBharatAdsSubsystem::ShowLoaded(FName RewardId, const FString& AdUnit)
{
#if BHARAT_HAS_PLATFORM_BRIDGE
	if (IBharatPlatformBridge* Bridge = GetBharatPlatformBridge())
	{
		Bridge->ShowRewardedAd(AdUnit, FBharatAdFinished::CreateWeakLambda(this, [this, RewardId, AdUnit](bool bRewarded, const FString& Impression, const FString& Error)
		{
			if (!bRewarded)
			{
				Finish(RewardId, Error == TEXT("dismissed_early") ? EBharatAdOutcome::Skipped : EBharatAdOutcome::Unavailable, Error);
				return;
			}
			const bharat::rules::FAdState Next = bharat::rules::RecordRewardedAd({AdsWatchedOnDay, IstDay}, FDateTime::UtcNow().ToUnixTimestamp());
			AdsWatchedOnDay = Next.AdsWatchedOnDay;
			IstDay = Next.IstDay;
			SaveState();
			ClaimReward(RewardId, AdUnit, Impression);
		}));
		return;
	}
#endif
	Finish(RewardId, EBharatAdOutcome::Unavailable, TEXT("no_platform"));
}

void UBharatAdsSubsystem::ClaimReward(FName RewardId, const FString& AdUnit, const FString& ImpressionId)
{
	UBharatBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UBharatBackendSubsystem>();
	const UBharatEconomySubsystem* Economy = GetGameInstance()->GetSubsystem<UBharatEconomySubsystem>();
	if (!Backend || !Economy)
	{
		Finish(RewardId, EBharatAdOutcome::RewardRefused, TEXT("offline"));
		return;
	}
	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("character_id"), Economy->GetActiveCharacterId());
	Payload->SetStringField(TEXT("reward_id"), RewardId.ToString());
	Payload->SetStringField(TEXT("ad_unit"), AdUnit);
	Payload->SetStringField(TEXT("ad_impression_id"), ImpressionId);
	Backend->CallRpc(TEXT("ads_claim_reward"), Payload, FBharatRpcComplete::CreateWeakLambda(this, [this, RewardId](const FBharatRpcResult& Result)
	{
		Finish(RewardId, Result.bOk ? EBharatAdOutcome::Rewarded : EBharatAdOutcome::RewardRefused, Result.Reason);
	}));
}

void UBharatAdsSubsystem::Finish(FName RewardId, EBharatAdOutcome Outcome, const FString& Detail)
{
	bBusy = false;
	if (UBharatAnalyticsSubsystem* Analytics = GetGameInstance()->GetSubsystem<UBharatAnalyticsSubsystem>())
	{
		Analytics->LogEvent(TEXT("rewarded_ad"), {{TEXT("reward"), RewardId.ToString()}, {TEXT("outcome"), StaticEnum<EBharatAdOutcome>()->GetNameStringByValue(static_cast<int64>(Outcome))}});
	}
	OnAdFinished.Broadcast(RewardId, Outcome, Detail);
}

void UBharatAdsSubsystem::SaveState() const
{
	UBharatAdsSave* Data = Cast<UBharatAdsSave>(UGameplayStatics::CreateSaveGameObject(UBharatAdsSave::StaticClass()));
	Data->AdsWatchedOnDay = AdsWatchedOnDay;
	Data->IstDay = IstDay;
	UGameplayStatics::SaveGameToSlot(Data, AdsSlot, 0);
}
