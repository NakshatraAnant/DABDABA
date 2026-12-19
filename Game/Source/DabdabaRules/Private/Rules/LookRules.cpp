// Copyright DABDABA. All rights reserved.

#include "Rules/LookRules.h"

#include <algorithm>
#include <cmath>

namespace dabdaba::rules
{
	namespace
	{
		constexpr double LookPi = 3.14159265358979323846;

		double Smooth(double From, double To, double Value)
		{
			const double T = Clamp((Value - From) / (To - From), 0.0, 1.0);
			return T * T * (3.0 - 2.0 * T);
		}

		std::uint64_t MixLook(std::uint64_t Z)
		{
			Z += 0x9E3779B97F4A7C15ull;
			Z = (Z ^ (Z >> 30)) * 0xBF58476D1CE4E5B9ull;
			Z = (Z ^ (Z >> 27)) * 0x94D049BB133111EBull;
			return Z ^ (Z >> 31);
		}

		/** 0..1, different for every stream of the same seed. */
		double Draw(std::uint64_t Seed, std::uint64_t Stream)
		{
			return static_cast<double>(MixLook(Seed ^ MixLook(Stream)) >> 11) * (1.0 / 9007199254740992.0);
		}

		struct FSunShares
		{
			double Night = 0.0;
			double Blue = 0.0;
			double Low = 0.0;
			double Day = 0.0;
		};

		/** The day by the height of the sun: night below -12 degrees, blue hour at -5, low sun at 2 to 7, day above 25. */
		FSunShares SharesOf(double ElevationDeg)
		{
			const double AboveNight = Smooth(-12.0, -6.0, ElevationDeg);
			const double AboveBlue = Smooth(-4.0, 2.0, ElevationDeg);
			const double AboveLow = Smooth(7.0, 25.0, ElevationDeg);
			return {1.0 - AboveNight, AboveNight * (1.0 - AboveBlue), AboveBlue * (1.0 - AboveLow), AboveLow};
		}
	}

	FLookWeights LookWeights(const FLookMoment& Moment)
	{
		FSunShares Sun = SharesOf(Moment.SunElevationDeg);
		FLookWeights Out{};
		const auto Add = [&Out](ELookPreset Preset, double Weight) { Out[static_cast<std::size_t>(Preset)] += Weight; };

		// Rain clouds hide the sun, but they do not light up the night.
		const double Cloud = Smooth(0.05, 0.4, Moment.Rain);
		Add(ELookPreset::Monsoon, Cloud * (Sun.Day + Sun.Low));
		Sun.Day *= 1.0 - Cloud;
		Sun.Low *= 1.0 - Cloud;

		// The yellow-brown haze belongs to April and May. Winter haze only thickens the fog.
		const double Yellow = Moment.Month == 4 || Moment.Month == 5 ? Smooth(0.15, 0.45, Moment.Haze) : 0.0;
		Add(ELookPreset::Haze, Yellow * (Sun.Day + 0.4 * Sun.Low));
		Sun.Day *= 1.0 - Yellow;
		Sun.Low *= 1.0 - 0.4 * Yellow;

		Add(ELookPreset::Noon, Sun.Day);
		Add(Moment.bMorning ? ELookPreset::Dawn : ELookPreset::Golden, Sun.Low);
		Add(ELookPreset::BlueHour, Sun.Blue);
		Add(ELookPreset::Night, Sun.Night);
		return Out;
	}

	std::array<double, 4> BakedLightWeights(double SunElevationDeg, bool bMorning)
	{
		const FSunShares Sun = SharesOf(SunElevationDeg);
		// The blue hour is half night, half the low sun's sky.
		const double Low = Sun.Low + 0.5 * Sun.Blue;
		return {bMorning ? Low : 0.0, Sun.Day, bMorning ? 0.0 : Low, Sun.Night + 0.5 * Sun.Blue};
	}

	FWind WindAt(std::int64_t ServerUnixSeconds, double Rain, std::uint64_t WorldSeed)
	{
		const FGameTime Time = ComputeGameTime(ServerUnixSeconds);
		const double Hour = Time.DayFraction * 24.0;
		const bool bMonsoon = SeasonForMonth(Time.Month) == ESeason::Monsoon;
		// The sea breeze rises through the day and is strongest at about 15:00.
		const double Breeze = std::max(0.0, std::sin((Hour - 9.0) / 12.0 * LookPi));
		const double Base = bMonsoon ? 5.0 + 1.5 * Breeze : 1.0 + 3.5 * Breeze;

		// Gusts: smooth noise with a new value every 20 real seconds.
		constexpr std::int64_t GustSeconds = 20;
		const std::int64_t Cell = ServerUnixSeconds / GustSeconds;
		const double Fraction = static_cast<double>(ServerUnixSeconds - Cell * GustSeconds) / static_cast<double>(GustSeconds);
		const auto Gust = [WorldSeed](std::int64_t Index) { return Draw(WorldSeed, static_cast<std::uint64_t>(Index)); };
		const double Now = Gust(Cell) + (Gust(Cell + 1) - Gust(Cell)) * Smooth(0.0, 1.0, Fraction);

		FWind Out;
		Out.Speed = Base * (0.6 + 0.8 * Now) + 8.0 * Clamp(Rain, 0.0, 1.0) * Now;
		// Off the sea: the monsoon from the south-west, dry-season afternoons from the north-west, dry nights off the land.
		const double Towards = bMonsoon ? 45.0 : (Breeze > 0.0 ? 115.0 : 235.0);
		Out.TowardsDeg = Towards + 30.0 * (Now - 0.5);
		return Out;
	}

	FBodyWetness StepBodyWetness(const FBodyWetness& Now, const FBodyAir& Air, double Seconds)
	{
		const double Step = std::max(Seconds, 0.0);
		const double Rain = Air.bSheltered ? 0.0 : Clamp(Air.Rain, 0.0, 1.0);
		// Wading wets the legs: knee-deep water is half of the body.
		const double Wading = Clamp(Air.WaterDepthM, 0.0, 1.0);
		const double Damp = Clamp(Air.Humidity, 0.0, 1.0);
		FBodyWetness Out;
		// Heavy rain soaks through in under a minute. Drying takes minutes, longer in damp air.
		const double WetTarget = std::max(Smooth(0.02, 0.5, Rain), Wading);
		const double WetRate = WetTarget > Now.Wet ? 0.02 + 0.08 * std::max(Rain, Wading) : 0.008 * (1.2 - Damp) * (Air.TemperatureC > 32.0 ? 1.6 : 1.0);
		Out.Wet = Clamp(WetTarget + (Now.Wet - WetTarget) * std::exp(-WetRate * Step), 0.0, 1.0);

		// 27 degrees and dry is comfortable. Mumbai's damp heat and running are not.
		const double Heat = Air.TemperatureC + 8.0 * (Damp - 0.5) + 12.0 * Clamp(Air.Effort, 0.0, 1.0);
		const double SweatTarget = Smooth(27.0, 44.0, Heat);
		Out.Sweat = Clamp(SweatTarget + (Now.Sweat - SweatTarget) * std::exp(-0.02 * Step), 0.0, 1.0);
		return Out;
	}

	FVehicleWear VehicleWear(std::uint64_t Seed, double Damage, double Rain, double Haze, int StickerCount, int AccessoryCount)
	{
		const double Wet = Clamp(Rain, 0.0, 1.0);
		FVehicleWear Out;
		// No vehicle in the city is spotless. Rain washes dust off and throws mud up.
		Out.Dirt = Clamp((0.2 + 0.5 * Draw(Seed, 1) + 0.25 * Clamp(Haze, 0.0, 1.0)) * (1.0 - 0.6 * Wet), 0.0, 1.0);
		Out.Mud = Clamp(0.1 + 0.25 * Draw(Seed, 2) + 0.5 * Wet, 0.0, 1.0);
		Out.Dents = Clamp(0.25 * Draw(Seed, 3) * Draw(Seed, 4) + Clamp(Damage, 0.0, 1.0), 0.0, 1.0);
		Out.Fade = 0.6 * Draw(Seed, 5);
		if (StickerCount > 0 && Draw(Seed, 6) < 0.7)
		{
			Out.Sticker = std::min(static_cast<int>(Draw(Seed, 7) * StickerCount), StickerCount - 1);
		}
		for (int Index = 0; Index < std::min(AccessoryCount, 32); ++Index)
		{
			if (Draw(Seed, 16 + static_cast<std::uint64_t>(Index)) < 0.55)
			{
				Out.Accessories |= 1u << Index;
			}
		}
		return Out;
	}

	ECrowdRing CrowdRing(double DistanceM, double DrawDistanceM)
	{
		if (DistanceM < 60.0)
		{
			return ECrowdRing::Near;
		}
		if (DistanceM < 150.0)
		{
			return ECrowdRing::Far;
		}
		return DistanceM < std::min(DrawDistanceM, 400.0) ? ECrowdRing::Card : ECrowdRing::Hidden;
	}
}
