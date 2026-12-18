// Copyright [Working title]. All rights reserved.
//
// Sun and weather (docs/04_Art_and_UI.md, "Lighting, time of day, weather and effects"): a physical sun at Mumbai's
// real latitude for the game date and time, and weather that follows the real season. Weather is a pure function of
// the server clock and a world seed, so every phone and the server see the same rain without replicating it.

#pragma once

#include "Rules/GameClock.h"

#include <array>
#include <cstdint>

namespace bharat::rules
{
	inline constexpr double MumbaiLatitudeDeg = 18.94;
	inline constexpr double MumbaiLongitudeDeg = 72.835;
	inline constexpr double IstUtcOffsetHours = 5.5;

	struct FSolarPosition
	{
		/** Degrees above the horizon (negative at night). */
		double ElevationDeg = 0.0;
		/** Degrees clockwise from true north. */
		double AzimuthDeg = 0.0;
	};

	/** Day of the year, 1 = 1 January. */
	int DayOfYear(int Year, int Month, int Day);

	/**
	 * Sun position (NOAA general solar position equations, accurate to a fraction of a degree) for a local clock time
	 * LocalHour (decimal hours) on a civil date in a time zone UtcOffsetHours east of UTC.
	 */
	FSolarPosition SolarPosition(double LatitudeDeg, double LongitudeDeg, int Year, int Month, int Day, double LocalHour, double UtcOffsetHours);

	/** Sun position for the game clock at a server time: the real IST date and the game time of day (D-020). */
	FSolarPosition SolarPositionForGameTime(std::int64_t ServerUnixSeconds, double LatitudeDeg, double LongitudeDeg);

	struct FMonthClimate
	{
		/** Probability that a three-game-hour spell is rainy. */
		double RainChance = 0.0;
		/** Mean rain intensity 0..1 when it rains. */
		double RainIntensityMean = 0.0;
		double TempMinC = 20.0;
		double TempMaxC = 30.0;
		/** Relative humidity 0..1 in dry weather. */
		double Humidity = 0.6;
		/** Haze 0..1 (dry winter smog, summer humidity haze). */
		double Haze = 0.2;
		/** Probability that a heavy shower is a thunderstorm. */
		double ThunderChance = 0.0;
	};

	using FClimateTable = std::array<FMonthClimate, 12>;

	struct FWeatherConfig
	{
		/** Real seconds per weather cell (one game hour = 600 real seconds, D-020). */
		std::int64_t CellSeconds = 600;
		/** Cells per rain spell: rain comes in spells, not single-hour flickers. */
		int CellsPerSpell = 3;
		/** Metres of standing water drained away by storm drains before low streets flood. */
		double DrainageM = 0.15;
	};

	struct FWeatherSample
	{
		double RainIntensity = 0.0;
		double TemperatureC = 25.0;
		double Humidity = 0.6;
		double Haze = 0.2;
		bool bThunder = false;
		/** Road wetness 0..1 (drives tyre grip and wet-road reflections). */
		double Wetness = 0.0;
		/** Puddle depth in metres on ordinary roads. */
		double PuddleDepthM = 0.0;
		/** Water level in metres above the flood datum of low-lying streets. */
		double FloodLevelM = 0.0;
		ESeason Season = ESeason::DryWinter;
	};

	/** Rain intensity of one weather cell (no smoothing). Exposed for tests. */
	double CellRain(std::int64_t CellIndex, int Month, const FClimateTable& Climate, std::uint64_t WorldSeed, const FWeatherConfig& Config);

	/** Weather at a server time. */
	FWeatherSample WeatherAt(std::int64_t ServerUnixSeconds, const FClimateTable& Climate, std::uint64_t WorldSeed, const FWeatherConfig& Config = {});

	/** Depth of water over the ground at GroundZ when the low-street flood datum is DatumZ (both in metres). */
	double FloodDepthM(double GroundZ, double DatumZ, double FloodLevelM);

	/** A vehicle stalls when water reaches its air intake (the wading depth in traffic.json vehicle_physics). */
	bool ShouldStallInWater(double WaterDepthM, double WadingDepthM);

	/** Multiplier on thirst drain from heat (WS-D's needs read the temperature): 1 at 30 C, +4% per degree above. */
	double HeatThirstMultiplier(double TemperatureC);
}
