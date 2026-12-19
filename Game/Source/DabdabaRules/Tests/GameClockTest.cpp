// Copyright DABDABA. All rights reserved.

#include "DabdabaTest.h"
#include "Rules/GameClock.h"

using namespace dabdaba::rules;

DABDABA_TEST(GameClock, CivilDateRoundTrip)
{
	DABDABA_CHECK_EQ(DaysFromCivil(1970, 1, 1), 0);
	DABDABA_CHECK_EQ(DaysFromCivil(2000, 3, 1), 11017);
	DABDABA_CHECK_EQ(DaysFromCivil(2026, 12, 15), 20802);
}

DABDABA_TEST(GameClock, OneGameDayIsFourRealHours)
{
	// 2026-12-15 00:00 IST = 2026-12-14 18:30 UTC.
	const std::int64_t MidnightIst = DaysFromCivil(2026, 12, 15) * 86400 - (5 * 3600 + 1800);
	const FGameTime AtMidnight = ComputeGameTime(MidnightIst);
	DABDABA_CHECK_EQ(AtMidnight.Year, 2026);
	DABDABA_CHECK_EQ(AtMidnight.Month, 12);
	DABDABA_CHECK_EQ(AtMidnight.Day, 15);
	DABDABA_CHECK_EQ(AtMidnight.Hour, 0);
	DABDABA_CHECK_EQ(AtMidnight.Weekday, 1); // Tuesday

	// Two real hours later is game noon.
	const FGameTime TwoHoursLater = ComputeGameTime(MidnightIst + 2 * 3600);
	DABDABA_CHECK_EQ(TwoHoursLater.Hour, 12);
	DABDABA_CHECK_EQ(TwoHoursLater.Minute, 0);
	DABDABA_CHECK_NEAR(TwoHoursLater.DayFraction, 0.5, 1e-9);

	// Six game days per real day.
	DABDABA_CHECK_EQ(ComputeGameTime(MidnightIst + 86400).GameDayIndex - AtMidnight.GameDayIndex, 6);
	// One real minute is six game minutes.
	DABDABA_CHECK_EQ(ComputeGameTime(MidnightIst + 60).Minute, 6);
}

DABDABA_TEST(GameClock, NinePmIstEvent)
{
	const std::int64_t NoonIst = DaysFromCivil(2026, 12, 15) * 86400 + 12 * 3600 - (5 * 3600 + 1800);
	DABDABA_CHECK_EQ(SecondsUntilIstHour(NoonIst, 21), 9 * 3600);
	// At exactly 21:00 the next event is tomorrow.
	DABDABA_CHECK_EQ(SecondsUntilIstHour(NoonIst + 9 * 3600, 21), 86400);
}

DABDABA_TEST(GameClock, GameDaysBetween)
{
	DABDABA_CHECK_EQ(GameDaysBetween(0, 14399), 0);
	DABDABA_CHECK_EQ(GameDaysBetween(0, 14400), 1);
	DABDABA_CHECK_EQ(GameDaysBetween(0, 7 * 14400), 7);
}

DABDABA_TEST(GameClock, SeasonsFollowTheRealCalendar)
{
	DABDABA_CHECK(SeasonForMonth(1) == ESeason::DryWinter);
	DABDABA_CHECK(SeasonForMonth(2) == ESeason::DryWinter);
	DABDABA_CHECK(SeasonForMonth(4) == ESeason::Summer);
	DABDABA_CHECK(SeasonForMonth(6) == ESeason::Monsoon);
	DABDABA_CHECK(SeasonForMonth(9) == ESeason::Monsoon);
	DABDABA_CHECK(SeasonForMonth(10) == ESeason::PostMonsoon);
	DABDABA_CHECK(SeasonForMonth(12) == ESeason::DryWinter);
}
