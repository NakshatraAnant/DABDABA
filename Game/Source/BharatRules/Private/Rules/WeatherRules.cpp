// Copyright [Working title]. All rights reserved.

#include "Rules/WeatherRules.h"

#include <algorithm>

namespace bharat::rules
{
	namespace
	{
		constexpr double Pi = 3.14159265358979323846;
		constexpr double DegToRad = Pi / 180.0;
		constexpr double RadToDeg = 180.0 / Pi;

		std::int64_t FloorDivW(std::int64_t A, std::int64_t B)
		{
			const std::int64_t Q = A / B;
			return (A % B != 0 && ((A < 0) != (B < 0))) ? Q - 1 : Q;
		}

		std::uint64_t MixW(std::uint64_t Z)
		{
			Z += 0x9E3779B97F4A7C15ull;
			Z = (Z ^ (Z >> 30)) * 0xBF58476D1CE4E5B9ull;
			Z = (Z ^ (Z >> 27)) * 0x94D049BB133111EBull;
			return Z ^ (Z >> 31);
		}

		double Unit(std::uint64_t Hash)
		{
			return static_cast<double>(Hash >> 11) * (1.0 / 9007199254740992.0);
		}

		bool IsLeap(int Year)
		{
			return (Year % 4 == 0 && Year % 100 != 0) || Year % 400 == 0;
		}

		const FMonthClimate& ClimateFor(const FClimateTable& Climate, int Month)
		{
			return Climate[static_cast<std::size_t>(Clamp(Month, 1, 12) - 1)];
		}

		int MonthOfCell(std::int64_t CellIndex, const FWeatherConfig& Config)
		{
			return ComputeGameTime(CellIndex * Config.CellSeconds).Month;
		}
	}

	int DayOfYear(int Year, int Month, int Day)
	{
		static const int Cumulative[12] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
		const int SafeMonth = Clamp(Month, 1, 12);
		return Cumulative[SafeMonth - 1] + Day + ((SafeMonth > 2 && IsLeap(Year)) ? 1 : 0);
	}

	FSolarPosition SolarPosition(double LatitudeDeg, double LongitudeDeg, int Year, int Month, int Day, double LocalHour, double UtcOffsetHours)
	{
		const double DaysInYear = IsLeap(Year) ? 366.0 : 365.0;
		const double N = static_cast<double>(DayOfYear(Year, Month, Day));
		const double UtcHour = LocalHour - UtcOffsetHours;
		const double Gamma = 2.0 * Pi / DaysInYear * (N - 1.0 + (UtcHour - 12.0) / 24.0);

		const double EqTimeMinutes = 229.18 * (0.000075 + 0.001868 * std::cos(Gamma) - 0.032077 * std::sin(Gamma)
			- 0.014615 * std::cos(2.0 * Gamma) - 0.040849 * std::sin(2.0 * Gamma));
		const double Declination = 0.006918 - 0.399912 * std::cos(Gamma) + 0.070257 * std::sin(Gamma)
			- 0.006758 * std::cos(2.0 * Gamma) + 0.000907 * std::sin(2.0 * Gamma)
			- 0.002697 * std::cos(3.0 * Gamma) + 0.00148 * std::sin(3.0 * Gamma);

		const double TimeOffsetMinutes = EqTimeMinutes + 4.0 * LongitudeDeg - 60.0 * UtcOffsetHours;
		const double TrueSolarMinutes = LocalHour * 60.0 + TimeOffsetMinutes;
		const double HourAngle = (TrueSolarMinutes / 4.0 - 180.0) * DegToRad;
		const double Latitude = LatitudeDeg * DegToRad;

		const double CosZenith = Clamp(std::sin(Latitude) * std::sin(Declination) + std::cos(Latitude) * std::cos(Declination) * std::cos(HourAngle), -1.0, 1.0);
		const double Zenith = std::acos(CosZenith);

		FSolarPosition Out;
		Out.ElevationDeg = 90.0 - Zenith * RadToDeg;
		// Azimuth measured from south, westward positive, then turned to "clockwise from north".
		const double FromSouth = std::atan2(std::sin(HourAngle), std::cos(HourAngle) * std::sin(Latitude) - std::tan(Declination) * std::cos(Latitude));
		double Azimuth = FromSouth * RadToDeg + 180.0;
		Azimuth = std::fmod(Azimuth + 360.0, 360.0);
		Out.AzimuthDeg = Azimuth;
		return Out;
	}

	FSolarPosition SolarPositionForGameTime(std::int64_t ServerUnixSeconds, double LatitudeDeg, double LongitudeDeg)
	{
		const FGameTime Time = ComputeGameTime(ServerUnixSeconds);
		return SolarPosition(LatitudeDeg, LongitudeDeg, Time.Year, Time.Month, Time.Day, Time.DayFraction * 24.0, IstUtcOffsetHours);
	}

	double CellRain(std::int64_t CellIndex, int Month, const FClimateTable& Climate, std::uint64_t WorldSeed, const FWeatherConfig& Config)
	{
		const FMonthClimate& C = ClimateFor(Climate, Month);
		const int Spell = std::max(Config.CellsPerSpell, 1);
		const std::int64_t SpellIndex = FloorDivW(CellIndex, Spell);
		const std::uint64_t SpellHash = MixW(WorldSeed ^ MixW(static_cast<std::uint64_t>(SpellIndex) * 0x2545F4914F6CDD1Dull));
		if (Unit(SpellHash) >= C.RainChance)
		{
			return 0.0;
		}
		const std::uint64_t CellHash = MixW(SpellHash ^ static_cast<std::uint64_t>(CellIndex));
		// Within a spell the rain varies from a drizzle to a downpour around the month's mean.
		return Clamp(C.RainIntensityMean * (0.4 + 1.2 * Unit(CellHash)), 0.05, 1.0);
	}

	FWeatherSample WeatherAt(std::int64_t ServerUnixSeconds, const FClimateTable& Climate, std::uint64_t WorldSeed, const FWeatherConfig& Config)
	{
		FWeatherSample Out;
		const std::int64_t CellLength = std::max<std::int64_t>(Config.CellSeconds, 1);
		const std::int64_t Cell = FloorDivW(ServerUnixSeconds, CellLength);
		const double Fraction = static_cast<double>(ServerUnixSeconds - Cell * CellLength) / static_cast<double>(CellLength);
		const FGameTime Time = ComputeGameTime(ServerUnixSeconds);
		const FMonthClimate& Month = ClimateFor(Climate, Time.Month);
		Out.Season = SeasonForMonth(Time.Month);

		// Smooth (cosine) blend between this cell and the next so showers build up and ease off.
		const double Now = CellRain(Cell, Time.Month, Climate, WorldSeed, Config);
		const double Next = CellRain(Cell + 1, MonthOfCell(Cell + 1, Config), Climate, WorldSeed, Config);
		const double Blend = 0.5 - 0.5 * std::cos(Fraction * Pi);
		Out.RainIntensity = Now + (Next - Now) * Blend;

		// Temperature: daily low near 06:00, high near 14:30 game time; rain cools the air.
		const double Hour = Time.DayFraction * 24.0;
		double Shape;
		if (Hour >= 6.0 && Hour <= 14.5)
		{
			Shape = 0.5 - 0.5 * std::cos((Hour - 6.0) / 8.5 * Pi);
		}
		else
		{
			const double SinceHigh = Hour > 14.5 ? Hour - 14.5 : Hour + 24.0 - 14.5;
			Shape = 0.5 + 0.5 * std::cos(SinceHigh / 15.5 * Pi);
		}
		Out.TemperatureC = Month.TempMinC + (Month.TempMaxC - Month.TempMinC) * Shape - 4.0 * Out.RainIntensity;
		Out.Humidity = Clamp(Month.Humidity + 0.35 * Out.RainIntensity, 0.0, 1.0);
		Out.Haze = Clamp(Month.Haze * (1.0 - 0.5 * Out.RainIntensity), 0.0, 1.0);
		const std::uint64_t ThunderHash = MixW(WorldSeed ^ 0x7468756E646572ull ^ static_cast<std::uint64_t>(Cell));
		Out.bThunder = Out.RainIntensity > 0.6 && Unit(ThunderHash) < Month.ThunderChance;

		// Water on the ground integrates the last twelve game hours of rain, drying faster in the heat.
		const double DryRate = Out.TemperatureC > 32.0 ? 0.5 : 0.3;
		double Wetness = 0.0;
		double Puddles = 0.0;
		double Flood = 0.0;
		for (int Back = 0; Back < 12; ++Back)
		{
			const std::int64_t PastCell = Cell - Back;
			const double Rain = Back == 0 ? Out.RainIntensity : CellRain(PastCell, MonthOfCell(PastCell, Config), Climate, WorldSeed, Config);
			const double Age = static_cast<double>(Back);
			Wetness = std::max(Wetness, 2.0 * Rain * std::exp(-DryRate * Age));
			if (Back < 6)
			{
				Puddles += Rain * std::exp(-0.25 * Age);
			}
			Flood += Rain * 0.12 * std::exp(-0.15 * Age);
		}
		Out.Wetness = Clamp(Wetness, 0.0, 1.0);
		Out.PuddleDepthM = std::min(0.03, 0.01 * Puddles);
		Out.FloodLevelM = std::max(0.0, Flood - Config.DrainageM);
		return Out;
	}

	double FloodDepthM(double GroundZ, double DatumZ, double FloodLevelM)
	{
		if (FloodLevelM <= 0.0)
		{
			return 0.0;
		}
		return std::max(0.0, DatumZ + FloodLevelM - GroundZ);
	}

	bool ShouldStallInWater(double WaterDepthM, double WadingDepthM)
	{
		return WadingDepthM > 0.0 && WaterDepthM > WadingDepthM;
	}

	double HeatThirstMultiplier(double TemperatureC)
	{
		return 1.0 + 0.04 * std::max(TemperatureC - 30.0, 0.0);
	}
}
