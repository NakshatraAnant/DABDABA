// Copyright DABDABA. All rights reserved.

#include "DabdabaTest.h"
#include "Rules/WeatherRules.h"

#include <algorithm>

using namespace dabdaba::rules;

namespace
{
	// Same numbers as data/tables/traffic.json "climate" (Mumbai, Colaba observatory normals, rounded).
	FClimateTable MumbaiClimate()
	{
		FClimateTable C{};
		const double Rows[12][7] = {
			{0.00, 0.20, 19, 31, 0.60, 0.55, 0.00},
			{0.01, 0.20, 20, 32, 0.60, 0.50, 0.00},
			{0.01, 0.20, 23, 33, 0.65, 0.35, 0.00},
			{0.02, 0.25, 25, 33, 0.70, 0.30, 0.05},
			{0.06, 0.35, 27, 34, 0.72, 0.35, 0.20},
			{0.55, 0.60, 26, 32, 0.82, 0.15, 0.25},
			{0.75, 0.70, 25, 30, 0.86, 0.10, 0.15},
			{0.70, 0.60, 25, 30, 0.85, 0.10, 0.10},
			{0.50, 0.50, 25, 31, 0.82, 0.15, 0.20},
			{0.15, 0.40, 24, 33, 0.75, 0.25, 0.20},
			{0.04, 0.30, 22, 34, 0.65, 0.45, 0.05},
			{0.01, 0.20, 20, 32, 0.60, 0.55, 0.00},
		};
		for (std::size_t Index = 0; Index < 12; ++Index)
		{
			C[Index] = {Rows[Index][0], Rows[Index][1], Rows[Index][2], Rows[Index][3], Rows[Index][4], Rows[Index][5], Rows[Index][6]};
		}
		return C;
	}

	std::int64_t IstUnix(int Year, int Month, int Day, int Hour, int Minute)
	{
		return DaysFromCivil(Year, Month, Day) * 86400 + Hour * 3600 + Minute * 60 - (5 * 3600 + 1800);
	}

	double MaxElevation(int Year, int Month, int Day)
	{
		double Best = -90.0;
		for (double Hour = 10.0; Hour < 15.0; Hour += 1.0 / 60.0)
		{
			Best = std::max(Best, SolarPosition(MumbaiLatitudeDeg, MumbaiLongitudeDeg, Year, Month, Day, Hour, IstUtcOffsetHours).ElevationDeg);
		}
		return Best;
	}
}

DABDABA_TEST(WeatherRules, DayOfYear)
{
	DABDABA_CHECK_EQ(DayOfYear(2026, 1, 1), 1);
	DABDABA_CHECK_EQ(DayOfYear(2026, 12, 31), 365);
	DABDABA_CHECK_EQ(DayOfYear(2028, 12, 31), 366);
	DABDABA_CHECK_EQ(DayOfYear(2026, 3, 1), 60);
}

DABDABA_TEST(WeatherRules, MumbaiSunAtNoonThroughTheYear)
{
	// Summer solstice: the sun is almost overhead (90 - (23.44 - 18.94) = 85.5 degrees).
	DABDABA_CHECK_NEAR(MaxElevation(2026, 6, 21), 85.5, 0.6);
	// Winter solstice: 90 - (18.94 + 23.44) = 47.6 degrees, due south.
	DABDABA_CHECK_NEAR(MaxElevation(2026, 12, 21), 47.6, 0.6);
	const FSolarPosition DecemberNoon = SolarPosition(MumbaiLatitudeDeg, MumbaiLongitudeDeg, 2026, 12, 21, 12.6, IstUtcOffsetHours);
	DABDABA_CHECK_NEAR(DecemberNoon.AzimuthDeg, 180.0, 6.0);
}

DABDABA_TEST(WeatherRules, MumbaiSunriseAndSunset)
{
	// Mumbai, 21 June: sunrise about 06:02 IST, sunset about 19:17 IST (geometric centre at about -0.8 degrees).
	DABDABA_CHECK_NEAR(SolarPosition(MumbaiLatitudeDeg, MumbaiLongitudeDeg, 2026, 6, 21, 6.0 + 2.0 / 60.0, IstUtcOffsetHours).ElevationDeg, -0.8, 1.0);
	DABDABA_CHECK_NEAR(SolarPosition(MumbaiLatitudeDeg, MumbaiLongitudeDeg, 2026, 6, 21, 19.0 + 17.0 / 60.0, IstUtcOffsetHours).ElevationDeg, -0.8, 1.0);
	// Morning sun is in the east, evening sun in the west.
	const FSolarPosition Morning = SolarPosition(MumbaiLatitudeDeg, MumbaiLongitudeDeg, 2026, 3, 20, 8.0, IstUtcOffsetHours);
	const FSolarPosition Evening = SolarPosition(MumbaiLatitudeDeg, MumbaiLongitudeDeg, 2026, 3, 20, 17.0, IstUtcOffsetHours);
	DABDABA_CHECK(Morning.AzimuthDeg > 60.0 && Morning.AzimuthDeg < 120.0);
	DABDABA_CHECK(Evening.AzimuthDeg > 240.0 && Evening.AzimuthDeg < 300.0);
	// Midnight: below the horizon.
	DABDABA_CHECK(SolarPosition(MumbaiLatitudeDeg, MumbaiLongitudeDeg, 2026, 6, 21, 0.0, IstUtcOffsetHours).ElevationDeg < -30.0);
}

DABDABA_TEST(WeatherRules, GameClockDrivesTheSun)
{
	// Two real hours after IST midnight it is game noon: the sun is high.
	const std::int64_t GameNoon = IstUnix(2026, 6, 21, 2, 0);
	DABDABA_CHECK(SolarPositionForGameTime(GameNoon, MumbaiLatitudeDeg, MumbaiLongitudeDeg).ElevationDeg > 75.0); // solar noon is at about 12:39 IST
	// One real hour after midnight is game 06:00.
	DABDABA_CHECK(std::fabs(SolarPositionForGameTime(IstUnix(2026, 6, 21, 1, 0), MumbaiLatitudeDeg, MumbaiLongitudeDeg).ElevationDeg) < 2.0);
}

DABDABA_TEST(WeatherRules, MonsoonRainsAndWinterIsDry)
{
	const FClimateTable Climate = MumbaiClimate();
	const FWeatherConfig Config;
	int RainyJuly = 0;
	int RainyDecember = 0;
	const int Samples = 600;
	for (int Index = 0; Index < Samples; ++Index)
	{
		RainyJuly += WeatherAt(IstUnix(2026, 7, 1, 0, 0) + Index * 600, Climate, 77, Config).RainIntensity > 0.0 ? 1 : 0;
		RainyDecember += WeatherAt(IstUnix(2026, 12, 1, 0, 0) + Index * 600, Climate, 77, Config).RainIntensity > 0.0 ? 1 : 0;
	}
	DABDABA_CHECK(RainyJuly > Samples / 2);
	DABDABA_CHECK(RainyDecember < Samples / 20);
	DABDABA_CHECK(WeatherAt(IstUnix(2026, 7, 10, 3, 0), Climate, 77, Config).Season == ESeason::Monsoon);
	DABDABA_CHECK(WeatherAt(IstUnix(2026, 12, 15, 3, 0), Climate, 77, Config).Season == ESeason::DryWinter);
	DABDABA_CHECK(WeatherAt(IstUnix(2026, 4, 15, 3, 0), Climate, 77, Config).Season == ESeason::Summer);
}

DABDABA_TEST(WeatherRules, DeterministicForEveryPhone)
{
	const FClimateTable Climate = MumbaiClimate();
	const std::int64_t T = IstUnix(2026, 8, 3, 13, 17);
	const FWeatherSample A = WeatherAt(T, Climate, 1234);
	const FWeatherSample B = WeatherAt(T, Climate, 1234);
	DABDABA_CHECK_EQ(A.RainIntensity, B.RainIntensity);
	DABDABA_CHECK_EQ(A.TemperatureC, B.TemperatureC);
	DABDABA_CHECK_EQ(A.FloodLevelM, B.FloodLevelM);
	// Smooth: one real second apart barely changes the rain.
	DABDABA_CHECK(std::fabs(WeatherAt(T + 1, Climate, 1234).RainIntensity - A.RainIntensity) < 0.02);
}

DABDABA_TEST(WeatherRules, TemperatureFollowsTheDay)
{
	const FClimateTable Climate = MumbaiClimate();
	// December 15, game 06:00 (real 01:00 IST) and game 14:30 (real 02:25 IST).
	const FWeatherSample Dawn = WeatherAt(IstUnix(2026, 12, 15, 1, 0), Climate, 5);
	const FWeatherSample Afternoon = WeatherAt(IstUnix(2026, 12, 15, 2, 25), Climate, 5);
	DABDABA_CHECK_NEAR(Dawn.TemperatureC + 4.0 * Dawn.RainIntensity, 20.0, 0.2);
	DABDABA_CHECK_NEAR(Afternoon.TemperatureC + 4.0 * Afternoon.RainIntensity, 32.0, 0.2);
	DABDABA_CHECK(HeatThirstMultiplier(40.0) > HeatThirstMultiplier(30.0));
	DABDABA_CHECK_NEAR(HeatThirstMultiplier(25.0), 1.0, 1e-12);
}

DABDABA_TEST(WeatherRules, WetnessPuddlesAndFloodingFromRainHistory)
{
	FClimateTable AlwaysRain{};
	for (FMonthClimate& Month : AlwaysRain)
	{
		Month = {1.0, 0.9, 25, 30, 0.85, 0.1, 0.0};
	}
	FClimateTable NeverRain{};
	for (FMonthClimate& Month : NeverRain)
	{
		Month = {0.0, 0.0, 25, 30, 0.6, 0.2, 0.0};
	}
	const std::int64_t T = IstUnix(2026, 7, 20, 10, 0);
	const FWeatherSample Wet = WeatherAt(T, AlwaysRain, 9);
	DABDABA_CHECK(Wet.RainIntensity > 0.3);
	DABDABA_CHECK_NEAR(Wet.Wetness, 1.0, 1e-9);
	DABDABA_CHECK(Wet.PuddleDepthM > 0.01);
	DABDABA_CHECK(Wet.FloodLevelM > 0.2);
	const FWeatherSample Dry = WeatherAt(T, NeverRain, 9);
	DABDABA_CHECK_EQ(Dry.Wetness, 0.0);
	DABDABA_CHECK_EQ(Dry.FloodLevelM, 0.0);
	DABDABA_CHECK(!Dry.bThunder);
	// A low street 0.1 m below the datum floods by level + 0.1; a raised road stays dry.
	DABDABA_CHECK_NEAR(FloodDepthM(2.9, 3.0, 0.3), 0.4, 1e-9);
	DABDABA_CHECK_NEAR(FloodDepthM(4.0, 3.0, 0.3), 0.0, 1e-9);
	DABDABA_CHECK_NEAR(FloodDepthM(2.0, 3.0, 0.0), 0.0, 1e-9);
	// Scooters (0.25 m wading depth) stall where an SUV (0.5 m) drives through.
	DABDABA_CHECK(ShouldStallInWater(0.4, 0.25));
	DABDABA_CHECK(!ShouldStallInWater(0.4, 0.5));
}
