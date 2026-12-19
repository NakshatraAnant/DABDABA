// Copyright DABDABA. All rights reserved.

#include "Platform/DabdabaAdsSubsystem.h"

#include "Backend/DabdabaBackendSubsystem.h"
#include "Backend/DabdabaBackendTypes.h"
#include "Dom/JsonObject.h"
#include "Economy/DabdabaEconomySubsystem.h"
#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "Platform/DabdabaAnalyticsSubsystem.h"
#include "Platform/DabdabaConsentSubsystem.h"
#include "Platform/DabdabaIntegritySubsystem.h"
#include "Platform/DabdabaPlatformBridgeAccess.h"
#include "Platform/DabdabaPlatformTypes.h"
#include "Platform/DabdabaRemoteConfigSubsystem.h"
#include "Rules/StoreRules.h"

namespace
{
	const TCHAR* AdsSlot = TEXT("DabdabaAds");
}

void UDabdabaAdsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Collection.InitializeDependency<UDabdabaConsentSubsystem>();
	Collection.InitializeDependency<UDabdabaIntegritySubsystem>();
	Collection.InitializeDependency<UDabdabaRemoteConfigSubsystem>();
	Super::Initialize(Collection);
	if (const UDabdabaAdsSave* Saved = Cast<UDabdabaAdsSave>(UGameplayStatics::LoadGameFromSlot(AdsSlot, 0)))
	{
		AdsWatchedOnDay = Saved->AdsWatchedOnDay;
		IstDay = Saved->IstDay;
	}
	SyncAdPersonalisation();
}

bool UDabdabaAdsSubsystem::IsEnabled() const
{
	const UDabdabaRemoteConfigSubsystem* Config = GetGameInstance()->GetSubsystem<UDabdabaRemoteConfigSubsystem>();
	return ComputeEnabled(UDabdabaPlatformSettings::Get()->bIncludeRewardedAds, Config && Config->GetBool(TEXT("ads.rewarded_enabled"), false));
}

bool UDabdabaAdsSubsystem::WantsPersonalisedAds() const
{
	const UDabdabaConsentSubsystem* Consent = GetGameInstance()->GetSubsystem<UDabdabaConsentSubsystem>();
	const UDabdabaIntegritySubsystem* Integrity = GetGameInstance()->GetSubsystem<UDabdabaIntegritySubsystem>();
	return Consent && !Consent->NeedsConsent() && Consent->GetConsent().bPersonalisedAds
		&& Integrity && Integrity->GetAgeVerification() == EDabdabaAgeVerification::VerifiedAdult;
}

void UDabdabaAdsSubsystem::SyncAdPersonalisation()
{
	if (!IsEnabled())
	{
		return;
	}
	const bool bPersonalised = WantsPersonalisedAds();
	if (bAdsInitialised && bPersonalised == bPersonalisedApplied)
	{
		return;
	}
#if DABDABA_HAS_PLATFORM_BRIDGE
	if (IDabdabaPlatformBridge* Bridge = GetDabdabaPlatformBridge())
	{
		Bridge->InitialiseAds(bPersonalised, UDabdabaPlatformSettings::Get()->MaxAdContentRating);
		bAdsInitialised = true;
		bPersonalisedApplied = bPersonalised;
	}
#endif
}

bool UDabdabaAdsSubsystem::IsKnownReward(FName RewardId)
{
	return RewardId == TEXT("double_tips") || RewardId == TEXT("skip_jail_minute") || RewardId == TEXT("fuel_topup");
}

int32 UDabdabaAdsSubsystem::GetDailyMax() const
{
	const UDabdabaRemoteConfigSubsystem* Config = GetGameInstance()->GetSubsystem<UDabdabaRemoteConfigSubsystem>();
	// store.json rewarded_ads.daily_max; the store rule caps it at 5 whatever remote config says.
	return FMath::Clamp(Config ? Config->GetInt(TEXT("ads.daily_max"), 5) : 5, 0, 5);
}

int32 UDabdabaAdsSubsystem::GetAdsRemainingToday() const
{
	if (!IsEnabled())
	{
		return 0;
	}
	dabdaba::rules::FAdState State;
	State.AdsWatchedOnDay = AdsWatchedOnDay;
	State.IstDay = IstDay;
	return dabdaba::rules::RewardedAdsRemaining(State, FDateTime::UtcNow().ToUnixTimestamp(), GetDailyMax());
}

void UDabdabaAdsSubsystem::WatchAdForReward(FName RewardId)
{
	if (bBusy || !IsKnownReward(RewardId))
	{
		return;
	}
	if (!IsEnabled())
	{
		Finish(RewardId, EDabdabaAdOutcome::Unavailable, TEXT("ads_disabled"));
		return;
	}
	dabdaba::rules::FAdState State;
	State.AdsWatchedOnDay = AdsWatchedOnDay;
	State.IstDay = IstDay;
	if (!dabdaba::rules::CanShowRewardedAd(State, FDateTime::UtcNow().ToUnixTimestamp(), GetDailyMax(), /*bPlayerInitiated*/ true))
	{
		Finish(RewardId, EDabdabaAdOutcome::DailyCapReached, FString());
		return;
	}
	bBusy = true;
	SyncAdPersonalisation();
	const FString AdUnit = UDabdabaPlatformSettings::Get()->RewardedAdUnitId;
#if DABDABA_HAS_PLATFORM_BRIDGE
	if (IDabdabaPlatformBridge* Bridge = GetDabdabaPlatformBridge())
	{
		if (Bridge->IsRewardedAdReady(AdUnit))
		{
			ShowLoaded(RewardId, AdUnit);
			return;
		}
		Bridge->LoadRewardedAd(AdUnit, FDabdabaAdLoaded::CreateWeakLambda(this, [this, RewardId, AdUnit](bool bOk, const FString& Error)
		{
			if (bOk)
			{
				ShowLoaded(RewardId, AdUnit);
			}
			else
			{
				Finish(RewardId, EDabdabaAdOutcome::Unavailable, Error);
			}
		}));
		return;
	}
#endif
	Finish(RewardId, EDabdabaAdOutcome::Unavailable, TEXT("no_platform"));
}

void UDabdabaAdsSubsystem::ShowLoaded(FName RewardId, const FString& AdUnit)
{
#if DABDABA_HAS_PLATFORM_BRIDGE
	if (IDabdabaPlatformBridge* Bridge = GetDabdabaPlatformBridge())
	{
		Bridge->ShowRewardedAd(AdUnit, FDabdabaAdFinished::CreateWeakLambda(this, [this, RewardId, AdUnit](bool bRewarded, const FString& Impression, const FString& Error)
		{
			if (!bRewarded)
			{
				Finish(RewardId, Error == TEXT("dismissed_early") ? EDabdabaAdOutcome::Skipped : EDabdabaAdOutcome::Unavailable, Error);
				return;
			}
			const dabdaba::rules::FAdState Next = dabdaba::rules::RecordRewardedAd({AdsWatchedOnDay, IstDay}, FDateTime::UtcNow().ToUnixTimestamp());
			AdsWatchedOnDay = Next.AdsWatchedOnDay;
			IstDay = Next.IstDay;
			SaveState();
			ClaimReward(RewardId, AdUnit, Impression);
		}));
		return;
	}
#endif
	Finish(RewardId, EDabdabaAdOutcome::Unavailable, TEXT("no_platform"));
}

void UDabdabaAdsSubsystem::ClaimReward(FName RewardId, const FString& AdUnit, const FString& ImpressionId)
{
	UDabdabaBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UDabdabaBackendSubsystem>();
	const UDabdabaEconomySubsystem* Economy = GetGameInstance()->GetSubsystem<UDabdabaEconomySubsystem>();
	if (!Backend || !Economy)
	{
		Finish(RewardId, EDabdabaAdOutcome::RewardRefused, TEXT("offline"));
		return;
	}
	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("character_id"), Economy->GetActiveCharacterId());
	Payload->SetStringField(TEXT("reward_id"), RewardId.ToString());
	Payload->SetStringField(TEXT("ad_unit"), AdUnit);
	Payload->SetStringField(TEXT("ad_impression_id"), ImpressionId);
	Backend->CallRpc(TEXT("ads_claim_reward"), Payload, FDabdabaRpcComplete::CreateWeakLambda(this, [this, RewardId](const FDabdabaRpcResult& Result)
	{
		Finish(RewardId, Result.bOk ? EDabdabaAdOutcome::Rewarded : EDabdabaAdOutcome::RewardRefused, Result.Reason);
	}));
}

void UDabdabaAdsSubsystem::Finish(FName RewardId, EDabdabaAdOutcome Outcome, const FString& Detail)
{
	bBusy = false;
	if (UDabdabaAnalyticsSubsystem* Analytics = GetGameInstance()->GetSubsystem<UDabdabaAnalyticsSubsystem>())
	{
		Analytics->LogEvent(TEXT("rewarded_ad"), {{TEXT("reward"), RewardId.ToString()}, {TEXT("outcome"), StaticEnum<EDabdabaAdOutcome>()->GetNameStringByValue(static_cast<int64>(Outcome))}});
	}
	OnAdFinished.Broadcast(RewardId, Outcome, Detail);
}

void UDabdabaAdsSubsystem::SaveState() const
{
	UDabdabaAdsSave* Data = Cast<UDabdabaAdsSave>(UGameplayStatics::CreateSaveGameObject(UDabdabaAdsSave::StaticClass()));
	Data->AdsWatchedOnDay = AdsWatchedOnDay;
	Data->IstDay = IstDay;
	UGameplayStatics::SaveGameToSlot(Data, AdsSlot, 0);
}
