// Copyright [Working title]. All rights reserved.

#include "Rules/DeviceTierRules.h"

#include <algorithm>
#include <cctype>

namespace bharat::rules
{
	namespace
	{
		std::string Lower(std::string_view In)
		{
			std::string Out(In);
			for (char& C : Out)
			{
				C = static_cast<char>(std::tolower(static_cast<unsigned char>(C)));
			}
			return Out;
		}

		const FDeviceTierSpec* FindSpec(EDeviceTier Tier, const std::vector<FDeviceTierSpec>& Specs)
		{
			for (const FDeviceTierSpec& Spec : Specs)
			{
				if (Spec.Tier == Tier)
				{
					return &Spec;
				}
			}
			return nullptr;
		}

		EDeviceTier Lower(EDeviceTier Tier)
		{
			return Tier == EDeviceTier::Ultra ? EDeviceTier::High : EDeviceTier::Standard;
		}
	}

	EDeviceTier TierFromRam(double RamGb, const std::vector<FDeviceTierSpec>& Specs)
	{
		EDeviceTier Best = EDeviceTier::Standard;
		for (const FDeviceTierSpec& Spec : Specs)
		{
			// RAM is reported slightly under the marketed size (a "6 GB" phone shows about 5.6 GB), so allow 0.5 GB.
			if (RamGb + 0.5 >= Spec.MinRamGb && static_cast<int>(Spec.Tier) > static_cast<int>(Best))
			{
				Best = Spec.Tier;
			}
		}
		return Best;
	}

	std::optional<EDeviceTier> TierFromChipset(std::string_view Chipset, const std::vector<FDeviceTierSpec>& Specs)
	{
		const std::string Name = Lower(Chipset);
		if (Name.empty() || Name == "unknown")
		{
			return std::nullopt;
		}
		std::optional<EDeviceTier> Found;
		for (const FDeviceTierSpec& Spec : Specs)
		{
			for (const std::string& Hint : Spec.ChipsetHints)
			{
				if (!Hint.empty() && Name.find(Lower(Hint)) != std::string::npos)
				{
					if (!Found || static_cast<int>(Spec.Tier) > static_cast<int>(*Found))
					{
						Found = Spec.Tier;
					}
				}
			}
		}
		return Found;
	}

	FTierDecision ChooseDeviceTier(const FDeviceFacts& Facts, const std::vector<FDeviceTierSpec>& Specs)
	{
		FTierDecision Decision;
		Decision.RamTier = TierFromRam(Facts.RamGb, Specs);
		const std::optional<EDeviceTier> Chip = TierFromChipset(Facts.Chipset, Specs);
		Decision.bChipsetKnown = Chip.has_value();
		Decision.ChipsetTier = Chip.value_or(Decision.RamTier);

		if (!Facts.bVulkan)
		{
			Decision.Tier = EDeviceTier::Standard;
			return Decision;
		}

		EDeviceTier Tier = Decision.RamTier;
		if (Chip && static_cast<int>(*Chip) < static_cast<int>(Tier))
		{
			Tier = *Chip;
		}
		if (Facts.bBenchmarkRan)
		{
			while (Tier != EDeviceTier::Standard)
			{
				const FDeviceTierSpec* Spec = FindSpec(Tier, Specs);
				if (!Spec || Facts.BenchmarkP10Fps >= Spec->BenchmarkMinP10Fps)
				{
					break;
				}
				Tier = Lower(Tier);
				Decision.bLoweredByBenchmark = true;
			}
		}
		Decision.Tier = Tier;
		return Decision;
	}

	EDeviceTier ResolveTier(EDeviceTier Automatic, std::optional<EDeviceTier> ManualOverride)
	{
		return ManualOverride.value_or(Automatic);
	}

	FFrameRatePolicy FrameRatePolicy(EDeviceTier Tier, bool bProfileAllows60, bool bPlayerWants60, bool bBatterySaver)
	{
		FFrameRatePolicy Policy;
		if (bBatterySaver)
		{
			Policy.MaxFps = 30;
			Policy.bReduceEffects = true;
			Policy.ScreenPercentageScale = 0.85;
			return Policy;
		}
		Policy.MaxFps = (Tier == EDeviceTier::Ultra && bProfileAllows60 && bPlayerWants60) ? 60 : 30;
		return Policy;
	}

	FBenchmarkStats ComputeBenchmarkStats(const std::vector<double>& FrameSeconds)
	{
		std::vector<double> Fps;
		Fps.reserve(FrameSeconds.size());
		for (const double Seconds : FrameSeconds)
		{
			if (Seconds > 0.0 && Seconds <= 1.0)
			{
				Fps.push_back(1.0 / Seconds);
			}
		}
		FBenchmarkStats Stats;
		Stats.Samples = static_cast<int>(Fps.size());
		if (Fps.empty())
		{
			return Stats;
		}
		std::sort(Fps.begin(), Fps.end());
		const std::size_t N = Fps.size();
		Stats.MedianFps = (N % 2 == 1) ? Fps[N / 2] : 0.5 * (Fps[N / 2 - 1] + Fps[N / 2]);
		Stats.P10Fps = Fps[(N - 1) / 10];
		return Stats;
	}

	std::optional<EDeviceTier> ParseDeviceTier(std::string_view Name)
	{
		const std::string L = Lower(Name);
		if (L == "standard")
		{
			return EDeviceTier::Standard;
		}
		if (L == "high")
		{
			return EDeviceTier::High;
		}
		if (L == "ultra")
		{
			return EDeviceTier::Ultra;
		}
		return std::nullopt;
	}
}
