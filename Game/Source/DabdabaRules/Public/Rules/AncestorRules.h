// Copyright DABDABA. All rights reserved.
//
// Inherited ancestor faces (docs/06_Story_campaign.md, "Your hero and the family line"). An ancestor is about 70% the
// player's hero and 30% the look of an era and region, with their own age, hair, scars and clothes. There is no
// randomness: the same hero always gets the same ancestors. The family mark never moves.

#pragma once

#include "Rules/AppearanceRules.h"
#include "Rules/DialogueRules.h"

#include <string>
#include <vector>

namespace dabdaba::rules::story
{
	struct FAncestorPreset
	{
		std::string Id;
		/** "hero" follows the hero; otherwise "feminine" or "masculine". */
		std::string Gender = "hero";
		bool bChild = false;
		/** Weights 0 to 1, in the order of the face sliders. */
		std::vector<double> EraMorphs;
		int EraSkinTone = 0;
		double HeightCm = 165.0;
		double WeightKg = 60.0;
		std::string Hair;
		std::string HairColour;
		std::string FacialHair;
		double AgeLines = 0.0;
		std::string Outfit;
	};

	/** One morph: the hero's weight and the era's weight mixed, kept within 0 to 1. */
	double BlendMorph(double HeroWeight, double EraWeight, double HeroShare);

	/** A hero's real morph weights: preset plus sliders, within 0 to 1. Missing sliders count as zero. */
	std::vector<double> FaceWeights(const std::vector<double>& PresetMorphs, const std::vector<double>& Sliders);

	/** The sliders that turn the same preset into the wanted weights. */
	std::vector<double> SlidersFor(const std::vector<double>& PresetMorphs, const std::vector<double>& Weights);

	EGrammar GrammarFor(const FAncestorPreset& Preset, EGrammar Hero);

	/** The ancestor's look. PresetMorphs are the morph weights of the hero's face preset, in slider order. */
	FAppearance MakeAncestor(const FAppearance& Hero, EGrammar HeroGrammar, const std::vector<double>& PresetMorphs, const FAncestorPreset& Preset, double HeroShare);

	/** How alike two faces are: 1 the same, 0 as far apart as morphs allow. */
	double FaceLikeness(const std::vector<double>& A, const std::vector<double>& B);

	/** Where a mark is drawn on the skin texture. */
	struct FMarkSite
	{
		std::string Id;
		/** "face" or "body": which texture. */
		std::string Part;
		double U = 0.0;
		double V = 0.0;
		/** Width as a fraction of the texture. */
		double Size = 0.0;
	};

	/** The mark's rectangle. It depends only on the site, so every ancestor has it in the same place. */
	struct FMarkRect
	{
		double MinU = 0.0;
		double MinV = 0.0;
		double MaxU = 0.0;
		double MaxV = 0.0;
	};

	/** False when the look has no known mark site. */
	bool PlaceMark(const std::vector<FMarkSite>& Sites, const FAppearance& Look, FMarkSite& OutSite, FMarkRect& OutRect);
}
