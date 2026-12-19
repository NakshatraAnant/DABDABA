// Copyright DABDABA. All rights reserved.

#include "DabdabaTest.h"
#include "Rules/GameClock.h"
#include "Rules/StoreRules.h"

#include <set>

using namespace dabdaba::rules;

namespace
{
	/** Unix seconds for an IST wall-clock time. */
	std::int64_t Ist(int Year, int Month, int Day, int Hour, int Minute = 0)
	{
		return DaysFromCivil(Year, Month, Day) * 86400 + Hour * 3600 + Minute * 60 - (5 * 3600 + 1800);
	}
}

DABDABA_TEST(StoreRules, FirstPurchaseDoubled)
{
	DABDABA_CHECK_EQ(GoldForPackPurchase(60, true, 0), static_cast<Gold>(120));
	DABDABA_CHECK_EQ(GoldForPackPurchase(60, true, 1), static_cast<Gold>(60));
	DABDABA_CHECK_EQ(GoldForPackPurchase(60, false, 0), static_cast<Gold>(60));
	DABDABA_CHECK_EQ(GoldForPackPurchase(0, true, 0), static_cast<Gold>(0));
}

DABDABA_TEST(StoreRules, VipCapsAndDailyClaim)
{
	DABDABA_CHECK_EQ(ClampVipBonusPercent(25), 10);
	DABDABA_CHECK_EQ(ClampVipBonusPercent(5), 5);
	DABDABA_CHECK_EQ(ClampVipBonusPercent(-3), 0);

	const std::int64_t Until = Ist(2026, 12, 31, 0);
	DABDABA_CHECK(CanClaimVipDaily(Ist(2026, 12, 15, 9), Until, 0));
	DABDABA_CHECK(!CanClaimVipDaily(Ist(2026, 12, 15, 23, 59), Until, Ist(2026, 12, 15, 9)));
	// IST midnight, not UTC midnight, resets the claim.
	DABDABA_CHECK(CanClaimVipDaily(Ist(2026, 12, 16, 0, 1), Until, Ist(2026, 12, 15, 23, 59)));
	DABDABA_CHECK(!CanClaimVipDaily(Until, Until, 0));
}

DABDABA_TEST(StoreRules, StarterPackNeverOnFirstLaunch)
{
	FStarterPackState State;
	State.TotalPlaytimeSeconds = 2 * 3600;
	State.LaunchCount = 1;
	DABDABA_CHECK(!IsStarterPackEligible(State)); // played two hours in the first session: still not offered
	State.LaunchCount = 2;
	DABDABA_CHECK(IsStarterPackEligible(State));
	State.TotalPlaytimeSeconds = 59 * 60;
	DABDABA_CHECK(!IsStarterPackEligible(State));
	State.TotalPlaytimeSeconds = 60 * 60;
	DABDABA_CHECK(IsStarterPackEligible(State));
	State.bAlreadyPurchased = true;
	DABDABA_CHECK(!IsStarterPackEligible(State));
}

DABDABA_TEST(StoreRules, RewardedAdCaps)
{
	FAdState State;
	const std::int64_t Morning = Ist(2026, 12, 15, 9);
	DABDABA_CHECK_EQ(RewardedAdsRemaining(State, Morning, 5), 5);
	DABDABA_CHECK(!CanShowRewardedAd(State, Morning, 5, false)); // never forced
	for (int I = 0; I < 5; ++I)
	{
		DABDABA_CHECK(CanShowRewardedAd(State, Morning, 5, true));
		State = RecordRewardedAd(State, Morning);
	}
	DABDABA_CHECK(!CanShowRewardedAd(State, Morning, 5, true));
	DABDABA_CHECK_EQ(RewardedAdsRemaining(State, Ist(2026, 12, 16, 0, 0), 5), 5);

	DABDABA_CHECK_EQ(DoubleTipsBonus(450, 300), static_cast<Rupees>(300));
	DABDABA_CHECK_EQ(DoubleTipsBonus(120, 300), static_cast<Rupees>(120));
	DABDABA_CHECK_EQ(JailMinutesSkippable(0, 1, 6), 1);
	DABDABA_CHECK_EQ(JailMinutesSkippable(1, 1, 6), 0);
	DABDABA_CHECK_EQ(JailMinutesSkippable(0, 1, 0), 0);
}

DABDABA_TEST(StoreRules, SeasonPass)
{
	DABDABA_CHECK_EQ(PassTierForXp(0, 1000, 50), 0);
	DABDABA_CHECK_EQ(PassTierForXp(12500, 1000, 50), 12);
	DABDABA_CHECK_EQ(PassTierForXp(999999, 1000, 50), 50);
	DABDABA_CHECK(CanClaimPassTier(12, EPassTrack::Free, 12, false, false, 50));
	DABDABA_CHECK(!CanClaimPassTier(12, EPassTrack::Premium, 12, false, false, 50));
	DABDABA_CHECK(CanClaimPassTier(12, EPassTrack::Premium, 12, true, false, 50));
	DABDABA_CHECK(!CanClaimPassTier(13, EPassTrack::Free, 12, true, false, 50));
	DABDABA_CHECK(!CanClaimPassTier(5, EPassTrack::Free, 12, true, true, 50));
	DABDABA_CHECK(!CanClaimPassTier(0, EPassTrack::Free, 12, true, false, 50));
}

DABDABA_TEST(StoreRules, MondayRotation)
{
	// 2026-12-14 is a Monday. The rotation turns at 10:00 IST.
	const std::int64_t Before = StoreRotationWeek(Ist(2026, 12, 14, 9, 59), 0, 10);
	const std::int64_t After = StoreRotationWeek(Ist(2026, 12, 14, 10, 0), 0, 10);
	DABDABA_CHECK_EQ(After, Before + 1);
	DABDABA_CHECK_EQ(StoreRotationWeek(Ist(2026, 12, 20, 23, 0), 0, 10), After); // Sunday night, same week
	DABDABA_CHECK_EQ(StoreRotationWeek(Ist(2026, 12, 21, 10, 0), 0, 10), After + 1);

	const std::vector<std::size_t> A = FeaturedIndices(30, After, 6);
	const std::vector<std::size_t> B = FeaturedIndices(30, After, 6);
	DABDABA_CHECK(A == B);
	DABDABA_CHECK_EQ(A.size(), static_cast<std::size_t>(6));
	DABDABA_CHECK_EQ(std::set<std::size_t>(A.begin(), A.end()).size(), static_cast<std::size_t>(6));
	DABDABA_CHECK(A != FeaturedIndices(30, After + 1, 6));
	DABDABA_CHECK_EQ(FeaturedIndices(3, After, 6).size(), static_cast<std::size_t>(3));
}

DABDABA_TEST(StoreRules, IndianNumberFormat)
{
	DABDABA_CHECK_EQ(FormatIndianNumber(0), std::string("0"));
	DABDABA_CHECK_EQ(FormatIndianNumber(999), std::string("999"));
	DABDABA_CHECK_EQ(FormatIndianNumber(1000), std::string("1,000"));
	DABDABA_CHECK_EQ(FormatIndianNumber(12450), std::string("12,450"));
	DABDABA_CHECK_EQ(FormatIndianNumber(100000), std::string("1,00,000"));
	DABDABA_CHECK_EQ(FormatIndianNumber(7500000), std::string("75,00,000"));
	DABDABA_CHECK_EQ(FormatIndianNumber(123456789), std::string("12,34,56,789"));
	DABDABA_CHECK_EQ(FormatIndianNumber(-5000), std::string("-5,000"));
}
