// Copyright DABDABA. All rights reserved.

#include "DabdabaTest.h"
#include "Rules/LookRules.h"

#include <cmath>
#include <numeric>

using namespace dabdaba::rules;

namespace
{
	double Of(const FLookWeights& Weights, ELookPreset Preset)
	{
		return Weights[static_cast<std::size_t>(Preset)];
	}

	std::int64_t LookIst(int Year, int Month, int Day, int Hour)
	{
		return DaysFromCivil(Year, Month, Day) * 86400 + Hour * 3600 - (5 * 3600 + 1800);
	}
}

DABDABA_TEST(LookRules, PresetsAddUpToOneAndNeverJump)
{
	for (const int Month : {1, 5, 7})
	{
		for (const double Rain : {0.0, 0.2, 0.9})
		{
			for (const bool bMorning : {true, false})
			{
				FLookWeights Last{};
				for (double Elevation = -90.0; Elevation <= 90.0; Elevation += 0.25)
				{
					const FLookWeights Now = LookWeights({Elevation, bMorning, Month, Rain, 0.35});
					DABDABA_CHECK_NEAR(std::accumulate(Now.begin(), Now.end(), 0.0), 1.0, 1e-9);
					for (std::size_t Index = 0; Index < Now.size(); ++Index)
					{
						DABDABA_CHECK(Now[Index] >= 0.0 && (Elevation == -90.0 || std::abs(Now[Index] - Last[Index]) < 0.08));
					}
					Last = Now;
					const std::array<double, 4> Baked = BakedLightWeights(Elevation, bMorning);
					DABDABA_CHECK_NEAR(Baked[0] + Baked[1] + Baked[2] + Baked[3], 1.0, 1e-9);
				}
			}
		}
	}
}

DABDABA_TEST(LookRules, EachRowOfTheLookBibleIsReached)
{
	DABDABA_CHECK_NEAR(Of(LookWeights({4.0, true, 1, 0.0, 0.3}), ELookPreset::Dawn), 1.0, 1e-9);
	DABDABA_CHECK_NEAR(Of(LookWeights({4.0, false, 1, 0.0, 0.3}), ELookPreset::Golden), 1.0, 1e-9);
	DABDABA_CHECK_NEAR(Of(LookWeights({60.0, true, 1, 0.0, 0.5}), ELookPreset::Noon), 1.0, 1e-9);
	DABDABA_CHECK_NEAR(Of(LookWeights({-5.0, false, 1, 0.0, 0.3}), ELookPreset::BlueHour), 1.0, 0.1);
	DABDABA_CHECK_NEAR(Of(LookWeights({-40.0, false, 7, 1.0, 0.1}), ELookPreset::Night), 1.0, 1e-9);
	DABDABA_CHECK_NEAR(Of(LookWeights({60.0, false, 7, 0.6, 0.1}), ELookPreset::Monsoon), 1.0, 1e-9);
	DABDABA_CHECK_NEAR(Of(LookWeights({60.0, false, 5, 0.0, 0.5}), ELookPreset::Haze), 1.0, 1e-9);
}

DABDABA_TEST(LookRules, TheWindFollowsTheSeason)
{
	double Monsoon = 0.0;
	double Winter = 0.0;
	for (int Step = 0; Step < 200; ++Step)
	{
		const FWind Wet = WindAt(LookIst(2026, 7, 15, 0) + Step * 60, 0.5, 7);
		const FWind Dry = WindAt(LookIst(2026, 1, 15, 0) + Step * 60, 0.0, 7);
		DABDABA_CHECK(Wet.Speed >= 0.0 && Wet.Speed < 25.0 && Dry.Speed >= 0.0 && Dry.Speed < 8.0);
		// Blows towards the north-east.
		DABDABA_CHECK(Wet.TowardsDeg >= 30.0 && Wet.TowardsDeg <= 60.0);
		Monsoon += Wet.Speed;
		Winter += Dry.Speed;
	}
	DABDABA_CHECK(Monsoon > 1.5 * Winter);
	const FWind Again = WindAt(LookIst(2026, 7, 15, 3), 0.5, 7);
	DABDABA_CHECK_NEAR(Again.Speed, WindAt(LookIst(2026, 7, 15, 3), 0.5, 7).Speed, 1e-12);
}

DABDABA_TEST(LookRules, PeopleGetSoakedAndDryAgain)
{
	const FBodyAir Downpour{0.9, 26.0, 0.95, 0.0, false, 0.0};
	const FBodyWetness Soaked = StepBodyWetness({}, Downpour, 60.0);
	DABDABA_CHECK(Soaked.Wet > 0.95);
	FBodyAir Indoors = Downpour;
	Indoors.bSheltered = true;
	DABDABA_CHECK_NEAR(StepBodyWetness({}, Indoors, 600.0).Wet, 0.0, 1e-9);
	const FBodyWetness Dry = StepBodyWetness(Soaked, {0.0, 34.0, 0.5, 0.0, false, 0.0}, 900.0);
	DABDABA_CHECK(Dry.Wet < 0.05);
	// Wading wets the legs only.
	DABDABA_CHECK_NEAR(StepBodyWetness({}, {0.0, 28.0, 0.8, 0.5, false, 0.0}, 600.0).Wet, 0.5, 0.01);
	// The step length does not matter.
	FBodyWetness Small;
	for (int Step = 0; Step < 60; ++Step)
	{
		Small = StepBodyWetness(Small, Downpour, 0.5);
	}
	DABDABA_CHECK_NEAR(Small.Wet, StepBodyWetness({}, Downpour, 30.0).Wet, 1e-9);
	DABDABA_CHECK(StepBodyWetness({}, {0.0, 33.0, 0.8, 0.0, false, 1.0}, 300.0).Sweat > 0.9);
	DABDABA_CHECK(StepBodyWetness({}, {0.0, 22.0, 0.5, 0.0, false, 0.0}, 300.0).Sweat < 0.01);
}

DABDABA_TEST(LookRules, VehiclesAreWornButEachItsOwnWay)
{
	int Stickers = 0;
	for (std::uint64_t Seed = 1; Seed <= 200; ++Seed)
	{
		const FVehicleWear Wear = VehicleWear(Seed, 0.0, 0.0, 0.4, 4, 3);
		DABDABA_CHECK(Wear.Dirt >= 0.2 && Wear.Dirt <= 1.0 && Wear.Dents < 0.3 && Wear.Fade <= 0.6);
		DABDABA_CHECK(Wear.Sticker >= -1 && Wear.Sticker < 4 && Wear.Accessories < 8u);
		Stickers += Wear.Sticker >= 0 ? 1 : 0;
		const FVehicleWear Rainy = VehicleWear(Seed, 0.8, 1.0, 0.4, 4, 3);
		DABDABA_CHECK(Rainy.Dirt < Wear.Dirt && Rainy.Mud > Wear.Mud && Rainy.Dents >= 0.8);
		DABDABA_CHECK_EQ(Rainy.Sticker, Wear.Sticker);
	}
	DABDABA_CHECK(Stickers > 110 && Stickers < 170);
	DABDABA_CHECK_EQ(VehicleWear(5, 0.0, 0.0, 0.0, 0, 0).Sticker, -1);
}

DABDABA_TEST(LookRules, CrowdRingsEndAtTheDrawDistance)
{
	DABDABA_CHECK(CrowdRing(10.0, 700.0) == ECrowdRing::Near);
	DABDABA_CHECK(CrowdRing(100.0, 700.0) == ECrowdRing::Far);
	DABDABA_CHECK(CrowdRing(300.0, 700.0) == ECrowdRing::Card);
	DABDABA_CHECK(CrowdRing(450.0, 700.0) == ECrowdRing::Hidden);
	DABDABA_CHECK(CrowdRing(200.0, 180.0) == ECrowdRing::Hidden);
}
