// Copyright DABDABA. All rights reserved.

#include "Rules/AncestorRules.h"

#include "Rules/RulesCommon.h"

#include <cmath>
#include <cstddef>

namespace dabdaba::rules::story
{
	namespace
	{
		double UnitWeight(double Value)
		{
			return std::isfinite(Value) ? Clamp(Value, 0.0, 1.0) : 0.0;
		}

		double ValueAt(const std::vector<double>& Values, std::size_t Index, double Fallback)
		{
			return Index < Values.size() ? Values[Index] : Fallback;
		}
	}

	double BlendMorph(double HeroWeight, double EraWeight, double HeroShare)
	{
		const double Share = UnitWeight(HeroShare);
		return UnitWeight(UnitWeight(HeroWeight) * Share + UnitWeight(EraWeight) * (1.0 - Share));
	}

	std::vector<double> FaceWeights(const std::vector<double>& PresetMorphs, const std::vector<double>& Sliders)
	{
		std::vector<double> Weights;
		for (std::size_t Index = 0; Index < PresetMorphs.size(); ++Index)
		{
			Weights.push_back(UnitWeight(PresetMorphs[Index] + ValueAt(Sliders, Index, 0.0)));
		}
		return Weights;
	}

	std::vector<double> SlidersFor(const std::vector<double>& PresetMorphs, const std::vector<double>& Weights)
	{
		std::vector<double> Sliders;
		for (std::size_t Index = 0; Index < PresetMorphs.size(); ++Index)
		{
			Sliders.push_back(UnitWeight(ValueAt(Weights, Index, PresetMorphs[Index])) - UnitWeight(PresetMorphs[Index]));
		}
		return Sliders;
	}

	EGrammar GrammarFor(const FAncestorPreset& Preset, EGrammar Hero)
	{
		if (Preset.Gender == "feminine")
		{
			return EGrammar::Feminine;
		}
		return Preset.Gender == "masculine" ? EGrammar::Masculine : Hero;
	}

	FAppearance MakeAncestor(const FAppearance& Hero, EGrammar HeroGrammar, const std::vector<double>& PresetMorphs, const FAncestorPreset& Preset, double HeroShare)
	{
		const double Share = UnitWeight(HeroShare);
		// The family mark, the voice set, the face preset and the body type come straight from the hero.
		FAppearance Out = Hero;
		std::vector<double> Weights = FaceWeights(PresetMorphs, Hero.FaceSliders);
		for (std::size_t Index = 0; Index < Weights.size(); ++Index)
		{
			Weights[Index] = BlendMorph(Weights[Index], ValueAt(Preset.EraMorphs, Index, Weights[Index]), Share);
		}
		Out.FaceSliders = SlidersFor(PresetMorphs, Weights);
		Out.SkinTone = static_cast<int>(std::floor(Hero.SkinTone * Share + Preset.EraSkinTone * (1.0 - Share) + 0.5));
		// A child is never a small copy of an adult body.
		Out.HeightCm = Preset.bChild ? Preset.HeightCm : Hero.HeightCm * Share + Preset.HeightCm * (1.0 - Share);
		Out.WeightKg = Preset.bChild ? Preset.WeightKg : Hero.WeightKg * Share + Preset.WeightKg * (1.0 - Share);
		Out.Hair = Preset.Hair;
		Out.HairColour = Preset.HairColour;
		Out.FacialHair = !Preset.bChild && GrammarFor(Preset, HeroGrammar) == EGrammar::Masculine ? Preset.FacialHair : std::string();
		Out.AgeLines = UnitWeight(Preset.AgeLines);
		// Tattoos and modern clothes stay in the present.
		Out.Tattoos.clear();
		Out.Clothing = {};
		Out.Clothing[static_cast<std::size_t>(EClothingSlot::Top)] = Preset.Outfit;
		return Out;
	}

	double FaceLikeness(const std::vector<double>& A, const std::vector<double>& B)
	{
		const std::size_t Count = A.size() < B.size() ? A.size() : B.size();
		if (Count == 0)
		{
			return 0.0;
		}
		double Sum = 0.0;
		for (std::size_t Index = 0; Index < Count; ++Index)
		{
			Sum += std::abs(A[Index] - B[Index]);
		}
		return 1.0 - Sum / static_cast<double>(Count);
	}

	bool PlaceMark(const std::vector<FMarkSite>& Sites, const FAppearance& Look, FMarkSite& OutSite, FMarkRect& OutRect)
	{
		for (const FMarkSite& Site : Sites)
		{
			if (Site.Id == Look.MarkSite)
			{
				const double Half = Site.Size / 2.0;
				OutSite = Site;
				OutRect = {Site.U - Half, Site.V - Half, Site.U + Half, Site.V + Half};
				return true;
			}
		}
		return false;
	}
}
