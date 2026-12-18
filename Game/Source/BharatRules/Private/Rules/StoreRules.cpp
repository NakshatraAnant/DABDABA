// Copyright [Working title]. All rights reserved.

#include "Rules/StoreRules.h"

#include <algorithm>
#include <numeric>

namespace bharat::rules
{
	namespace
	{
		constexpr std::int64_t IstOffsetSeconds = 5 * 3600 + 30 * 60;
		constexpr std::int64_t SecondsPerDay = 86400;

		std::int64_t FloorDiv(std::int64_t A, std::int64_t B)
		{
			const std::int64_t Q = A / B;
			return (A % B != 0 && ((A < 0) != (B < 0))) ? Q - 1 : Q;
		}

		/** splitmix64: a well-mixed, portable generator so every platform shuffles the same way. */
		std::uint64_t SplitMix(std::uint64_t& State)
		{
			std::uint64_t Z = (State += 0x9E3779B97F4A7C15ull);
			Z = (Z ^ (Z >> 30)) * 0xBF58476D1CE4E5B9ull;
			Z = (Z ^ (Z >> 27)) * 0x94D049BB133111EBull;
			return Z ^ (Z >> 31);
		}
	}

	std::int64_t IstDayIndex(std::int64_t UnixSecondsUtc)
	{
		return FloorDiv(UnixSecondsUtc + IstOffsetSeconds, SecondsPerDay);
	}

	Gold GoldForPackPurchase(Gold BaseGold, bool bFirstPurchaseDouble, int PreviousPurchasesOfThisPack)
	{
		if (BaseGold <= 0)
		{
			return 0;
		}
		return (bFirstPurchaseDouble && PreviousPurchasesOfThisPack <= 0) ? BaseGold * 2 : BaseGold;
	}

	int ClampVipBonusPercent(int Percent)
	{
		return Clamp(Percent, 0, VipBonusCeilingPercent);
	}

	bool CanClaimVipDaily(std::int64_t NowUnix, std::int64_t VipActiveUntilUnix, std::int64_t LastClaimUnix)
	{
		if (NowUnix >= VipActiveUntilUnix)
		{
			return false;
		}
		return LastClaimUnix <= 0 || IstDayIndex(LastClaimUnix) < IstDayIndex(NowUnix);
	}

	bool IsStarterPackEligible(const FStarterPackState& State)
	{
		if (State.bAlreadyPurchased || State.LaunchCount <= 1)
		{
			return false;
		}
		return State.TotalPlaytimeSeconds >= static_cast<std::int64_t>(State.MinPlaytimeMinutes) * 60;
	}

	int RewardedAdsRemaining(const FAdState& State, std::int64_t NowUnix, int DailyMax)
	{
		const int Watched = State.IstDay == IstDayIndex(NowUnix) ? State.AdsWatchedOnDay : 0;
		return std::max(0, DailyMax - Watched);
	}

	bool CanShowRewardedAd(const FAdState& State, std::int64_t NowUnix, int DailyMax, bool bPlayerInitiated)
	{
		return bPlayerInitiated && RewardedAdsRemaining(State, NowUnix, DailyMax) > 0;
	}

	FAdState RecordRewardedAd(const FAdState& State, std::int64_t NowUnix)
	{
		const std::int64_t Today = IstDayIndex(NowUnix);
		FAdState Next;
		Next.IstDay = Today;
		Next.AdsWatchedOnDay = (State.IstDay == Today ? State.AdsWatchedOnDay : 0) + 1;
		return Next;
	}

	Rupees DoubleTipsBonus(Rupees ShiftTips, Rupees MaxValueCash)
	{
		if (ShiftTips <= 0 || MaxValueCash <= 0)
		{
			return 0;
		}
		return std::min(ShiftTips, MaxValueCash);
	}

	int JailMinutesSkippable(int AlreadySkippedThisSentence, int MaxPerSentence, int MinutesRemaining)
	{
		const int Allowance = std::max(0, MaxPerSentence - AlreadySkippedThisSentence);
		return std::min(Allowance, std::max(0, MinutesRemaining));
	}

	int PassTierForXp(std::int64_t PassXp, int XpPerTier, int Tiers)
	{
		if (PassXp <= 0 || XpPerTier <= 0 || Tiers <= 0)
		{
			return 0;
		}
		const std::int64_t Reached = PassXp / XpPerTier;
		return static_cast<int>(std::min<std::int64_t>(Reached, Tiers));
	}

	bool CanClaimPassTier(int Tier, EPassTrack Track, int ReachedTier, bool bPremiumOwned, bool bAlreadyClaimed, int Tiers)
	{
		if (Tier < 1 || Tier > Tiers || Tier > ReachedTier || bAlreadyClaimed)
		{
			return false;
		}
		return Track == EPassTrack::Free || bPremiumOwned;
	}

	std::int64_t StoreRotationWeek(std::int64_t NowUnix, int RotationWeekday, int RotationHourIst)
	{
		// 1970-01-01 was a Thursday (weekday 3 with Monday = 0). Shift time so each rotation instant starts a new week.
		const std::int64_t IstSeconds = NowUnix + IstOffsetSeconds;
		const std::int64_t SinceEpochRotation = IstSeconds - (static_cast<std::int64_t>((RotationWeekday - 3 + 7) % 7) * SecondsPerDay) -
			static_cast<std::int64_t>(RotationHourIst) * 3600;
		return FloorDiv(SinceEpochRotation, 7 * SecondsPerDay);
	}

	std::vector<std::size_t> FeaturedIndices(std::size_t PoolSize, std::int64_t Week, std::size_t Count)
	{
		std::vector<std::size_t> Indices(PoolSize);
		std::iota(Indices.begin(), Indices.end(), std::size_t{0});
		std::uint64_t State = static_cast<std::uint64_t>(Week) * 0x2545F4914F6CDD1Dull + 0x51ED270B27ull;
		for (std::size_t I = PoolSize; I > 1; --I)
		{
			const std::size_t J = static_cast<std::size_t>(SplitMix(State) % I);
			std::swap(Indices[I - 1], Indices[J]);
		}
		Indices.resize(std::min(Count, PoolSize));
		return Indices;
	}

	std::string FormatIndianNumber(std::int64_t Value)
	{
		const bool bNegative = Value < 0;
		// Work on the unsigned magnitude so INT64_MIN does not overflow.
		std::uint64_t Magnitude = bNegative ? (~static_cast<std::uint64_t>(Value) + 1u) : static_cast<std::uint64_t>(Value);
		std::string Digits = std::to_string(Magnitude);
		std::string Out;
		const std::size_t N = Digits.size();
		for (std::size_t I = 0; I < N; ++I)
		{
			const std::size_t FromRight = N - I;
			Out += Digits[I];
			if (FromRight > 1 && FromRight - 1 >= 3 && ((FromRight - 1 == 3) || ((FromRight - 1) > 3 && (FromRight - 1 - 3) % 2 == 0)))
			{
				Out += ',';
			}
		}
		return bNegative ? "-" + Out : Out;
	}
}
