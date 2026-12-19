// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"

#include "DabdabaLiveOpsTypes.generated.h"

DABDABA_API DECLARE_LOG_CATEGORY_EXTERN(LogDabdabaLiveOps, Log, All);

/** A looks-only item (data/tables/store.json cosmetics). Gold price 0 means earned, not sold. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaCosmeticRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cosmetic") FString Id;
	/** outfit, vehicle_skin, emote, home_decor, accessory, horn, phone_wallpaper. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cosmetic") FString Kind;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cosmetic") FString DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cosmetic") int32 Gold = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cosmetic") bool bStore = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cosmetic") FString Collection;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cosmetic") FString Vehicle;
};

/** A Gold pack sold through Google Play Billing (store.json gold_packs). */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaStoreProductRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Store") FString Sku;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Store") int32 PriceInr = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Store") int32 Gold = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Store") bool bFirstPurchaseDouble = false;
};

/** VIP subscription (store.json vip). Bonuses are capped at 10% (D-030). */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaVipTierRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VIP") FString Sku;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VIP") int32 PriceInr = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VIP") int32 Days = 30;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VIP") int32 DailyGold = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VIP") int32 QueuePriority = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VIP") int32 ExtraGarageSlots = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VIP") FString Badge;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VIP") int32 XpBonusPercent = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "VIP") int32 CashBonusPercent = 0;
};

/** A scheduled event or season (data/tables/events.json). Weekday 0 = Monday; times are IST. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaLiveEventRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Event") FString Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Event") FString DisplayName;
	/** daily, weekly, store_rotation, season. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Event") FString Kind;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Event") int32 Weekday = -1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Event") int32 StartHourIst = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Event") int32 StartMinute = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Event") int32 DurationMinutes = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Event") TArray<FString> Variants;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Event") int32 NotifyMinutesBefore = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Event") bool bPush = false;
	/** Seasons only: inclusive dates, YYYY-MM-DD in IST. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Event") FString StartDate;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Event") FString EndDate;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Event") FString Theme;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Event") FString Collection;
};

/** One occurrence of an event computed by the scheduler. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaEventOccurrence
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Event") FName EventId;
	UPROPERTY(BlueprintReadOnly, Category = "Event") FString Kind;
	UPROPERTY(BlueprintReadOnly, Category = "Event") FString DisplayName;
	UPROPERTY(BlueprintReadOnly, Category = "Event") int64 StartUnix = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Event") int64 EndUnix = 0;
	/** Chosen deterministically from the occurrence's start, so every server and client agrees. */
	UPROPERTY(BlueprintReadOnly, Category = "Event") FString Variant;

	bool IsActive(int64 NowUnix) const { return NowUnix >= StartUnix && NowUnix < EndUnix; }
};

/** The store as the backend sent it (store_catalog), never prices decided by the client. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaStoreOffer
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Store") FString Id;
	UPROPERTY(BlueprintReadOnly, Category = "Store") FString Kind;
	UPROPERTY(BlueprintReadOnly, Category = "Store") FString DisplayName;
	UPROPERTY(BlueprintReadOnly, Category = "Store") int32 PriceGold = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Store") int32 PriceInr = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Store") int32 GoldAmount = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Store") FString Collection;
	UPROPERTY(BlueprintReadOnly, Category = "Store") bool bOwned = false;
	UPROPERTY(BlueprintReadOnly, Category = "Store") bool bFeatured = false;
	/** Localised price from Google Play when known ("₹49.00"), else empty. */
	UPROPERTY(BlueprintReadOnly, Category = "Store") FString PlayPrice;
};

USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaPassStatus
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Pass") int32 Season = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Pass") int64 EndsUnixMs = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Pass") int32 Tiers = 50;
	UPROPERTY(BlueprintReadOnly, Category = "Pass") int32 XpPerTier = 1000;
	UPROPERTY(BlueprintReadOnly, Category = "Pass") int64 Xp = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Pass") int32 ReachedTier = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Pass") bool bPremium = false;
	UPROPERTY(BlueprintReadOnly, Category = "Pass") TArray<int32> ClaimedFree;
	UPROPERTY(BlueprintReadOnly, Category = "Pass") TArray<int32> ClaimedPremium;
};
