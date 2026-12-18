// Copyright [Working title]. All rights reserved.
//
// Automatic graphics tier (docs/02_Technical_design.md, "Graphics tiers": picked on first launch from the chipset,
// RAM and a 15-second benchmark; players can change it). Thresholds come from data/tables/device_tiers.json.

#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace bharat::rules
{
	enum class EDeviceTier : int
	{
		Standard = 0,
		High = 1,
		Ultra = 2
	};

	struct FDeviceTierSpec
	{
		EDeviceTier Tier = EDeviceTier::Standard;
		double MinRamGb = 0.0;
		/** 10th-percentile frame rate the benchmark must reach to keep this tier. */
		double BenchmarkMinP10Fps = 0.0;
		/** Case-insensitive prefixes or substrings of chipset names that are capable of this tier at most. */
		std::vector<std::string> ChipsetHints;
	};

	struct FDeviceFacts
	{
		double RamGb = 0.0;
		std::string Chipset;
		bool bVulkan = true;
		bool bBenchmarkRan = false;
		double BenchmarkP10Fps = 0.0;
	};

	struct FTierDecision
	{
		EDeviceTier Tier = EDeviceTier::Standard;
		EDeviceTier RamTier = EDeviceTier::Standard;
		bool bChipsetKnown = false;
		EDeviceTier ChipsetTier = EDeviceTier::Standard;
		bool bLoweredByBenchmark = false;
	};

	/** Highest tier whose RAM minimum the phone meets. */
	EDeviceTier TierFromRam(double RamGb, const std::vector<FDeviceTierSpec>& Specs);

	/** The tier a known chipset is listed under (the highest match wins), or nothing for an unknown chipset. */
	std::optional<EDeviceTier> TierFromChipset(std::string_view Chipset, const std::vector<FDeviceTierSpec>& Specs);

	/**
	 * RAM sets the ceiling, a known chipset can lower it, and the benchmark lowers it further until the phone holds
	 * the tier's 10th-percentile frame rate. Without Vulkan the game runs Standard. The result is never raised by
	 * the benchmark: a fast run on a 4 GB phone still has 4 GB.
	 */
	FTierDecision ChooseDeviceTier(const FDeviceFacts& Facts, const std::vector<FDeviceTierSpec>& Specs);

	/** Manual override from settings wins over the automatic choice. */
	EDeviceTier ResolveTier(EDeviceTier Automatic, std::optional<EDeviceTier> ManualOverride);

	struct FFrameRatePolicy
	{
		int MaxFps = 30;
		bool bReduceEffects = false;
		/** Multiplier on the tier's screen percentage. */
		double ScreenPercentageScale = 1.0;
	};

	/** 30 fps everywhere; 60 fps only on Ultra when the profile allows it, the player asks and battery saver is off. */
	FFrameRatePolicy FrameRatePolicy(EDeviceTier Tier, bool bProfileAllows60, bool bPlayerWants60, bool bBatterySaver);

	struct FBenchmarkStats
	{
		int Samples = 0;
		double MedianFps = 0.0;
		double P10Fps = 0.0;
	};

	/** Frame-rate statistics from frame times in seconds; frames longer than 1 s (hitches, loading) are ignored. */
	FBenchmarkStats ComputeBenchmarkStats(const std::vector<double>& FrameSeconds);

	/** Parses "standard" / "high" / "ultra" (any case). */
	std::optional<EDeviceTier> ParseDeviceTier(std::string_view Name);
}
