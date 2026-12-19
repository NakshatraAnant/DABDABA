// Copyright DABDABA. All rights reserved.
//
// Character creator rules (docs/01_Game_design.md, "Character creator"; design/mockups/Creator.dc.html): 24 face
// presets, 12 skin tones, 4 body types, height, weight, hair, facial hair, tattoos, age lines and 8 clothing slots.
// The server and Nakama both validate an appearance before a character is created; this is the game-side check.
// Option lists and limits come from data/tables/appearance.json.

#pragma once

#include "Rules/RulesCommon.h"

#include <array>
#include <set>
#include <string>
#include <vector>

namespace dabdaba::rules
{
	/** Clothing slots from docs/04_Art_and_UI.md, "Characters and clothing", in this order. */
	enum class EClothingSlot : int
	{
		Top,
		Bottom,
		Footwear,
		Outerwear,
		Head,
		Face,
		Wrist,
		Bag,
		Count
	};

	constexpr int ClothingSlotCount = static_cast<int>(EClothingSlot::Count);

	bool ClothingSlotFromName(const std::string& Name, EClothingSlot& Out);
	const char* ClothingSlotName(EClothingSlot Slot);

	struct FAppearanceLimits
	{
		int FacePresets = 24;
		int SkinTones = 12;
		int BodyTypes = 4;
		double HeightMinCm = 145.0;
		double HeightMaxCm = 200.0;
		double WeightMinKg = 40.0;
		double WeightMaxKg = 130.0;
		/** Body-mass index range a real adult body can have; outside it the morphs break. */
		double BmiMin = 15.0;
		double BmiMax = 40.0;
		int MaxTattoos = 6;
		/** Face sliders are offsets around the preset. */
		double SliderMin = -1.0;
		double SliderMax = 1.0;
		int MaxFaceSliders = 32;
	};

	/** Ids that exist in appearance.json for each list. */
	struct FAppearanceCatalog
	{
		std::set<std::string> Hair;
		std::set<std::string> HairColours;
		std::set<std::string> FacialHair;
		std::set<std::string> Tattoos;
		/** The family birthmark (docs/06): its shape, and its place on the skin. */
		std::set<std::string> MarkShapes;
		std::set<std::string> MarkSites;
		std::set<std::string> Voices;
		/** Clothing item id to the slot it fits. */
		std::vector<std::pair<std::string, EClothingSlot>> Clothing;

		bool ClothingFits(const std::string& ItemId, EClothingSlot Slot) const;
	};

	struct FAppearance
	{
		int FacePreset = 0;
		int SkinTone = 0;
		int BodyType = 0;
		double HeightCm = 170.0;
		double WeightKg = 65.0;
		std::string Hair;
		std::string HairColour;
		/** Empty means clean-shaven. */
		std::string FacialHair;
		std::vector<std::string> Tattoos;
		/** Every ancestor in the story carries this mark in the same place. */
		std::string MarkShape;
		std::string MarkSite;
		/** One of the four performed voice sets. It also decides the hero's grammatical gender in Hindi. */
		std::string Voice;
		/** 0 = none, 1 = deep age lines. */
		double AgeLines = 0.0;
		std::vector<double> FaceSliders;
		/** Empty string means the slot is empty. */
		std::array<std::string, ClothingSlotCount> Clothing{};
	};

	double BodyMassIndex(double HeightCm, double WeightKg);

	/** Every problem with an appearance, as short stable reasons ("face_preset_out_of_range", ...). Empty = valid. */
	std::vector<std::string> ValidateAppearance(const FAppearance& Appearance, const FAppearanceLimits& Limits, const FAppearanceCatalog& Catalog);

	/** Brings numbers into range (indices, height, weight, BMI, sliders, age lines) and drops unknown ids. */
	FAppearance SanitizeAppearance(const FAppearance& Appearance, const FAppearanceLimits& Limits, const FAppearanceCatalog& Catalog);

	struct FRgb
	{
		int R = 0;
		int G = 0;
		int B = 0;
	};

	/** Parses "#RRGGBB" (case-insensitive). */
	bool ParseHexColour(const std::string& Hex, FRgb& Out);

	/** WCAG relative luminance 0..1 of an sRGB colour (used to check the skin tones run evenly light to dark). */
	double RelativeLuminance(const FRgb& Colour);

	/** sRGB byte to linear 0..1, for material parameters. */
	double SrgbToLinear(int Channel);
}
