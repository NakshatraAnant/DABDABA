// Copyright [Working title]. All rights reserved.
//
// Store and monetisation rules (docs/01_Game_design.md, "Monetization design"; data/tables/store.json; DECISIONS.md
// D-032 to D-034). Nakama decides every grant; the client uses the same rules to show honest offers and to avoid
// asking for something the server will refuse.

#pragma once

#include "Rules/RulesCommon.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace bharat::rules
{
	/** IST calendar day index (days since 1970-01-01 in IST). Daily caps reset at IST midnight. */
	std::int64_t IstDayIndex(std::int64_t UnixSecondsUtc);

	/** Gold granted for a pack: doubled on the first purchase of that pack when the pack allows it (D-032). */
	Gold GoldForPackPurchase(Gold BaseGold, bool bFirstPurchaseDouble, int PreviousPurchasesOfThisPack);

	/** VIP perks can never exceed +10% XP or Cash (Game design, "VIP"). */
	constexpr int VipBonusCeilingPercent = 10;
	int ClampVipBonusPercent(int Percent);

	/** One daily Gold claim per IST day while VIP is active. */
	bool CanClaimVipDaily(std::int64_t NowUnix, std::int64_t VipActiveUntilUnix, std::int64_t LastClaimUnix);

	struct FStarterPackState
	{
		std::int64_t TotalPlaytimeSeconds = 0;
		int MinPlaytimeMinutes = 60;
		bool bAlreadyPurchased = false;
		/** 1 on the very first launch of the app. */
		int LaunchCount = 1;
	};

	/** Offered after the first hour of play, never on first launch, once per account. */
	bool IsStarterPackEligible(const FStarterPackState& State);

	struct FAdState
	{
		int AdsWatchedOnDay = 0;
		std::int64_t IstDay = -1;
	};

	/** Ads left today; the count resets at IST midnight. */
	int RewardedAdsRemaining(const FAdState& State, std::int64_t NowUnix, int DailyMax);

	/** An ad only ever plays because the player tapped for it (never forced). */
	bool CanShowRewardedAd(const FAdState& State, std::int64_t NowUnix, int DailyMax, bool bPlayerInitiated);

	/** Records a watched ad and returns the new state. */
	FAdState RecordRewardedAd(const FAdState& State, std::int64_t NowUnix);

	/** Bonus for "double this shift's tips": equal to the tips, capped (store.json max_value_cash). */
	Rupees DoubleTipsBonus(Rupees ShiftTips, Rupees MaxValueCash);

	/** Jail minutes an ad may skip for this sentence (store.json max_per_sentence). */
	int JailMinutesSkippable(int AlreadySkippedThisSentence, int MaxPerSentence, int MinutesRemaining);

	/** Season pass tier reached from pass XP, 0..Tiers. */
	int PassTierForXp(std::int64_t PassXp, int XpPerTier, int Tiers);

	enum class EPassTrack : int
	{
		Free,
		Premium
	};

	bool CanClaimPassTier(int Tier, EPassTrack Track, int ReachedTier, bool bPremiumOwned, bool bAlreadyClaimed, int Tiers);

	/**
	 * Store rotation week: increments every Monday at HourIst (store.json rotation). Weekday 0 = Monday.
	 * Featured items are a deterministic shuffle of the pool so every phone shows the same week.
	 */
	std::int64_t StoreRotationWeek(std::int64_t NowUnix, int RotationWeekday, int RotationHourIst);
	std::vector<std::size_t> FeaturedIndices(std::size_t PoolSize, std::int64_t Week, std::size_t Count);

	/** Indian digit grouping: 12450 -> "12,450", 100000 -> "1,00,000". */
	std::string FormatIndianNumber(std::int64_t Value);
}
