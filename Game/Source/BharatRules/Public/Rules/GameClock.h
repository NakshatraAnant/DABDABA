// Copyright [Working title]. All rights reserved.

#pragma once

#include "Rules/RulesCommon.h"

namespace bharat::rules
{
	/**
	 * Game time from real time (docs/01_Game_design.md: 1 game day = 4 real hours; DECISIONS.md D-020).
	 * The game calendar date is the real IST date; the clock runs six times faster and its midnight lines up
	 * with 00:00, 04:00, 08:00, 12:00, 16:00 and 20:00 IST.
	 */
	struct FGameClockConfig
	{
		std::int64_t RealSecondsPerGameDay = 14400;
		std::int64_t IstOffsetSeconds = 5 * 3600 + 30 * 60;
	};

	struct FGameTime
	{
		/** Real IST calendar date. */
		int Year = 1970;
		int Month = 1;
		int Day = 1;
		/** 0 = Monday ... 6 = Sunday, from the real IST date. */
		int Weekday = 0;
		/** Game time of day. */
		int Hour = 0;
		int Minute = 0;
		/** Fraction of the game day elapsed, 0..1. */
		double DayFraction = 0.0;
		/** Index of the current game day since the Unix epoch (6 per real day). */
		std::int64_t GameDayIndex = 0;
	};

	/** Converts Unix seconds (UTC) to game time. */
	FGameTime ComputeGameTime(std::int64_t UnixSecondsUtc, const FGameClockConfig& Config = {});

	/** Real seconds until the next occurrence of a real IST wall-clock hour (used by the 9 pm server event). */
	std::int64_t SecondsUntilIstHour(std::int64_t UnixSecondsUtc, int IstHour, const FGameClockConfig& Config = {});

	/** Number of whole game days between two real timestamps (used for document expiry and rent). */
	std::int64_t GameDaysBetween(std::int64_t FromUnixUtc, std::int64_t ToUnixUtc, const FGameClockConfig& Config = {});

	/** Converts a civil date to days since 1970-01-01 (proleptic Gregorian). Exposed for tests. */
	std::int64_t DaysFromCivil(int Year, int Month, int Day);
}

namespace bharat::rules
{
	/** Mumbai weather season from the real IST month (docs/04_Art_and_UI.md, "Weather from the real season"). */
	enum class ESeason : int
	{
		DryWinter,   // Nov-Feb: haze
		Summer,      // Mar-May: heat shimmer, thirst drains faster
		Monsoon,     // Jun-Sep: heavy rain, flooding, wet roads
		PostMonsoon  // Oct: clearing skies
	};

	ESeason SeasonForMonth(int Month);
}
