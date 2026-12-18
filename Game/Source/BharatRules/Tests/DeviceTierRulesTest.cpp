// Copyright [Working title]. All rights reserved.

#include "BharatTest.h"
#include "Rules/DeviceTierRules.h"

using namespace bharat::rules;

namespace
{
	/** Mirrors data/tables/device_tiers.json. */
	std::vector<FDeviceTierSpec> Specs()
	{
		return {
			{EDeviceTier::Standard, 4.0, 0.0, {"sm4", "sm6", "mt67", "mt68", "ums", "unisoc", "helio"}},
			{EDeviceTier::High, 6.0, 26.0, {"sm7", "sm8350", "sm8450", "sm8475", "mt6877", "mt6895", "mt6896", "mt6897", "mt6983", "s5e8835", "s5e8845"}},
			{EDeviceTier::Ultra, 8.0, 27.0, {"sm8550", "sm8650", "sm8750", "sm8850", "mt6985", "mt6989", "mt6991", "s5e9945", "tensor"}},
		};
	}
}

BHARAT_TEST(DeviceTierRules, RamSetsTheCeiling)
{
	BHARAT_CHECK(TierFromRam(3.6, Specs()) == EDeviceTier::Standard);
	BHARAT_CHECK(TierFromRam(5.6, Specs()) == EDeviceTier::High); // a "6 GB" phone reports about 5.6 GB
	BHARAT_CHECK(TierFromRam(7.5, Specs()) == EDeviceTier::Ultra);
	BHARAT_CHECK(TierFromRam(12.0, Specs()) == EDeviceTier::Ultra);
}

BHARAT_TEST(DeviceTierRules, ChipsetHints)
{
	BHARAT_CHECK(TierFromChipset("SM8650", Specs()) == EDeviceTier::Ultra);
	BHARAT_CHECK(TierFromChipset("Qualcomm SM7435", Specs()) == EDeviceTier::High);
	BHARAT_CHECK(TierFromChipset("MT6789", Specs()) == EDeviceTier::Standard);
	BHARAT_CHECK(!TierFromChipset("Unknown", Specs()).has_value());
	BHARAT_CHECK(!TierFromChipset("", Specs()).has_value());
	BHARAT_CHECK(!TierFromChipset("XYZ-9000", Specs()).has_value());
}

BHARAT_TEST(DeviceTierRules, ChooseTier)
{
	FDeviceFacts Flagship{11.2, "SM8650", true, true, 29.5};
	BHARAT_CHECK(ChooseDeviceTier(Flagship, Specs()).Tier == EDeviceTier::Ultra);

	// 12 GB of RAM on a budget chip stays Standard.
	FDeviceFacts BudgetBigRam{11.5, "SM6375", true, false, 0.0};
	const FTierDecision Budget = ChooseDeviceTier(BudgetBigRam, Specs());
	BHARAT_CHECK(Budget.Tier == EDeviceTier::Standard);
	BHARAT_CHECK(Budget.bChipsetKnown);

	// Flagship chip with 6 GB is capped by RAM.
	FDeviceFacts LowRam{5.7, "SM8550", true, false, 0.0};
	BHARAT_CHECK(ChooseDeviceTier(LowRam, Specs()).Tier == EDeviceTier::High);

	// Unknown chip, 8 GB, but a slow benchmark: lowered step by step.
	FDeviceFacts Slow{7.6, "Mystery", true, true, 22.0};
	const FTierDecision SlowDecision = ChooseDeviceTier(Slow, Specs());
	BHARAT_CHECK(SlowDecision.Tier == EDeviceTier::Standard);
	BHARAT_CHECK(SlowDecision.bLoweredByBenchmark);

	FDeviceFacts Medium{7.6, "Mystery", true, true, 26.5};
	BHARAT_CHECK(ChooseDeviceTier(Medium, Specs()).Tier == EDeviceTier::High);

	// A fast benchmark never raises a low-RAM phone.
	FDeviceFacts FastSmall{3.7, "Mystery", true, true, 60.0};
	BHARAT_CHECK(ChooseDeviceTier(FastSmall, Specs()).Tier == EDeviceTier::Standard);

	FDeviceFacts NoVulkan{11.0, "SM8650", false, false, 0.0};
	BHARAT_CHECK(ChooseDeviceTier(NoVulkan, Specs()).Tier == EDeviceTier::Standard);
}

BHARAT_TEST(DeviceTierRules, OverrideAndFrameRate)
{
	BHARAT_CHECK(ResolveTier(EDeviceTier::High, std::nullopt) == EDeviceTier::High);
	BHARAT_CHECK(ResolveTier(EDeviceTier::High, EDeviceTier::Standard) == EDeviceTier::Standard);
	BHARAT_CHECK(ResolveTier(EDeviceTier::Standard, EDeviceTier::Ultra) == EDeviceTier::Ultra);

	BHARAT_CHECK_EQ(FrameRatePolicy(EDeviceTier::Ultra, true, true, false).MaxFps, 60);
	BHARAT_CHECK_EQ(FrameRatePolicy(EDeviceTier::High, true, true, false).MaxFps, 30);
	BHARAT_CHECK_EQ(FrameRatePolicy(EDeviceTier::Ultra, false, true, false).MaxFps, 30);
	const FFrameRatePolicy Saver = FrameRatePolicy(EDeviceTier::Ultra, true, true, true);
	BHARAT_CHECK_EQ(Saver.MaxFps, 30);
	BHARAT_CHECK(Saver.bReduceEffects);
	BHARAT_CHECK(Saver.ScreenPercentageScale < 1.0);
}

BHARAT_TEST(DeviceTierRules, BenchmarkStats)
{
	std::vector<double> Frames;
	for (int I = 0; I < 90; ++I) Frames.push_back(1.0 / 30.0);
	for (int I = 0; I < 10; ++I) Frames.push_back(1.0 / 20.0);
	Frames.push_back(2.5); // a loading hitch is ignored
	const FBenchmarkStats Stats = ComputeBenchmarkStats(Frames);
	BHARAT_CHECK_EQ(Stats.Samples, 100);
	BHARAT_CHECK_NEAR(Stats.MedianFps, 30.0, 1e-6);
	BHARAT_CHECK_NEAR(Stats.P10Fps, 20.0, 1e-6);
	BHARAT_CHECK_EQ(ComputeBenchmarkStats({}).Samples, 0);
	BHARAT_CHECK(ParseDeviceTier("ULTRA") == EDeviceTier::Ultra);
	BHARAT_CHECK(!ParseDeviceTier("extreme").has_value());
}
