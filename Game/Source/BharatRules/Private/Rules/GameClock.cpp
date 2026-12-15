// Copyright [Working title]. All rights reserved.

#include "Rules/GameClock.h"

namespace bharat::rules
{
	namespace
	{
		constexpr std::int64_t SecondsPerRealDay = 86400;

		std::int64_t FloorDiv(std::int64_t A, std::int64_t B)
		{
			const std::int64_t Q = A / B;
			return (A % B != 0 && ((A < 0) != (B < 0))) ? Q - 1 : Q;
		}

		// Howard Hinnant's civil-from-days algorithm, valid for the whole int64 range we use.
		void CivilFromDays(std::int64_t Z, int& OutYear, int& OutMonth, int& OutDay)
		{
			Z += 719468;
			const std::int64_t Era = FloorDiv(Z, 146097);
			const std::int64_t Doe = Z - Era * 146097;
			const std::int64_t Yoe = (Doe - Doe / 1460 + Doe / 36524 - Doe / 146096) / 365;
			const std::int64_t Y = Yoe + Era * 400;
			const std::int64_t Doy = Doe - (365 * Yoe + Yoe / 4 - Yoe / 100);
			const std::int64_t Mp = (5 * Doy + 2) / 153;
			const std::int64_t D = Doy - (153 * Mp + 2) / 5 + 1;
			const std::int64_t M = Mp < 10 ? Mp + 3 : Mp - 9;
			OutYear = static_cast<int>(M <= 2 ? Y + 1 : Y);
			OutMonth = static_cast<int>(M);
			OutDay = static_cast<int>(D);
		}
	}

	std::int64_t DaysFromCivil(int Year, int Month, int Day)
	{
		const std::int64_t Y = static_cast<std::int64_t>(Year) - (Month <= 2 ? 1 : 0);
		const std::int64_t Era = FloorDiv(Y, 400);
		const std::int64_t Yoe = Y - Era * 400;
		const std::int64_t Mp = Month > 2 ? Month - 3 : Month + 9;
		const std::int64_t Doy = (153 * Mp + 2) / 5 + Day - 1;
		const std::int64_t Doe = Yoe * 365 + Yoe / 4 - Yoe / 100 + Doy;
		return Era * 146097 + Doe - 719468;
	}

	FGameTime ComputeGameTime(std::int64_t UnixSecondsUtc, const FGameClockConfig& Config)
	{
		FGameTime Out;
		const std::int64_t IstSeconds = UnixSecondsUtc + Config.IstOffsetSeconds;
		const std::int64_t IstDays = FloorDiv(IstSeconds, SecondsPerRealDay);
		CivilFromDays(IstDays, Out.Year, Out.Month, Out.Day);
		// 1970-01-01 was a Thursday (index 3 with Monday = 0).
		Out.Weekday = static_cast<int>(((IstDays % 7) + 7 + 3) % 7);

		const std::int64_t DayLength = Config.RealSecondsPerGameDay > 0 ? Config.RealSecondsPerGameDay : 14400;
		Out.GameDayIndex = FloorDiv(IstSeconds, DayLength);
		const std::int64_t IntoDay = IstSeconds - Out.GameDayIndex * DayLength;
		Out.DayFraction = static_cast<double>(IntoDay) / static_cast<double>(DayLength);
		const std::int64_t GameMinutes = (IntoDay * 1440) / DayLength;
		Out.Hour = static_cast<int>(GameMinutes / 60);
		Out.Minute = static_cast<int>(GameMinutes % 60);
		return Out;
	}

	std::int64_t SecondsUntilIstHour(std::int64_t UnixSecondsUtc, int IstHour, const FGameClockConfig& Config)
	{
		const std::int64_t IstSeconds = UnixSecondsUtc + Config.IstOffsetSeconds;
		const std::int64_t IntoDay = IstSeconds - FloorDiv(IstSeconds, SecondsPerRealDay) * SecondsPerRealDay;
		const std::int64_t Target = static_cast<std::int64_t>(Clamp(IstHour, 0, 23)) * 3600;
		const std::int64_t Delta = Target - IntoDay;
		return Delta > 0 ? Delta : Delta + SecondsPerRealDay;
	}

	std::int64_t GameDaysBetween(std::int64_t FromUnixUtc, std::int64_t ToUnixUtc, const FGameClockConfig& Config)
	{
		const std::int64_t DayLength = Config.RealSecondsPerGameDay > 0 ? Config.RealSecondsPerGameDay : 14400;
		return FloorDiv(ToUnixUtc - FromUnixUtc, DayLength);
	}
}

namespace bharat::rules
{
	ESeason SeasonForMonth(int Month)
	{
		if (Month >= 3 && Month <= 5)
		{
			return ESeason::Summer;
		}
		if (Month >= 6 && Month <= 9)
		{
			return ESeason::Monsoon;
		}
		if (Month == 10)
		{
			return ESeason::PostMonsoon;
		}
		return ESeason::DryWinter;
	}
}
