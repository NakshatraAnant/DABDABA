// Copyright DABDABA. All rights reserved.

#include "DabdabaTest.h"
#include "Rules/AppearanceRules.h"

#include <cmath>
#include <limits>

using namespace dabdaba::rules;

namespace
{
	// design/mockups/Creator.dc.html, light to dark. appearance.json uses the same hexes.
	const char* const MockupSkinTones[12] = {"#F3D9C4", "#EBC7A8", "#E0B48F", "#D4A27A", "#C68E63", "#B77B52",
		"#A66A45", "#94593A", "#80492F", "#6C3B26", "#58301F", "#45261A"};

	FAppearanceCatalog MakeCatalog()
	{
		FAppearanceCatalog Catalog;
		Catalog.Hair = {"hair_short_side_part", "hair_long_braid"};
		Catalog.HairColours = {"haircol_black", "haircol_grey"};
		Catalog.FacialHair = {"beard_full", "moustache_classic"};
		Catalog.Tattoos = {"tattoo_om_wrist", "tattoo_anchor_forearm", "tattoo_rose_shoulder"};
		Catalog.MarkShapes = {"mark_crescent", "mark_leaf"};
		Catalog.MarkSites = {"mark_site_cheek", "mark_site_wrist"};
		Catalog.Voices = {"voice_f1", "voice_m1"};
		Catalog.Clothing = {{"cloth_tshirt", EClothingSlot::Top}, {"cloth_jeans", EClothingSlot::Bottom}, {"gear_helmet", EClothingSlot::Head}};
		return Catalog;
	}

	FAppearance MakeValid()
	{
		FAppearance Appearance;
		Appearance.FacePreset = 23;
		Appearance.SkinTone = 5;
		Appearance.BodyType = 3;
		Appearance.HeightCm = 172.0;
		Appearance.WeightKg = 68.0;
		Appearance.Hair = "hair_short_side_part";
		Appearance.HairColour = "haircol_black";
		Appearance.FacialHair = "moustache_classic";
		Appearance.Tattoos = {"tattoo_om_wrist"};
		Appearance.AgeLines = 0.3;
		Appearance.FaceSliders = {0.2, -0.5};
		Appearance.Clothing[static_cast<std::size_t>(EClothingSlot::Top)] = "cloth_tshirt";
		Appearance.Clothing[static_cast<std::size_t>(EClothingSlot::Bottom)] = "cloth_jeans";
		return Appearance;
	}

	bool HasProblem(const std::vector<std::string>& Problems, const char* Reason)
	{
		for (const std::string& Problem : Problems)
		{
			if (Problem == Reason)
			{
				return true;
			}
		}
		return false;
	}
}

DABDABA_TEST(Appearance, FamilyMarkAndVoiceMustExist)
{
	const FAppearanceCatalog Catalog = MakeCatalog();
	FAppearance Look = MakeValid();
	DABDABA_CHECK(ValidateAppearance(Look, {}, Catalog).empty());
	Look = SanitizeAppearance(Look, {}, Catalog);
	DABDABA_CHECK_EQ(Look.MarkShape, std::string("mark_crescent"));
	DABDABA_CHECK_EQ(Look.MarkSite, std::string("mark_site_cheek"));
	DABDABA_CHECK_EQ(Look.Voice, std::string("voice_f1"));
	Look.MarkSite = "mark_site_wrist";
	Look.Voice = "voice_m1";
	DABDABA_CHECK_EQ(SanitizeAppearance(Look, {}, Catalog).MarkSite, std::string("mark_site_wrist"));
	DABDABA_CHECK_EQ(SanitizeAppearance(Look, {}, Catalog).Voice, std::string("voice_m1"));
	Look.MarkShape = "mark_skull";
	Look.Voice = "voice_famous_actor";
	const std::vector<std::string> Problems = ValidateAppearance(Look, {}, Catalog);
	DABDABA_CHECK(HasProblem(Problems, "unknown_family_mark"));
	DABDABA_CHECK(HasProblem(Problems, "unknown_voice"));
}

DABDABA_TEST(Appearance, MockupSkinTonesRunEvenlyLightToDark)
{
	double Previous = 2.0;
	for (const char* Hex : MockupSkinTones)
	{
		FRgb Colour;
		DABDABA_CHECK(ParseHexColour(Hex, Colour));
		const double Luminance = RelativeLuminance(Colour);
		DABDABA_CHECK(Luminance < Previous);
		Previous = Luminance;
	}
	FRgb First;
	DABDABA_CHECK(ParseHexColour("#f3d9c4", First));
	DABDABA_CHECK_EQ(First.R, 0xF3);
	DABDABA_CHECK_EQ(First.G, 0xD9);
	DABDABA_CHECK_EQ(First.B, 0xC4);
	FRgb Bad;
	DABDABA_CHECK(!ParseHexColour("F3D9C4", Bad));
	DABDABA_CHECK(!ParseHexColour("#F3D9CZ", Bad));
	DABDABA_CHECK(!ParseHexColour("#FFF", Bad));
	DABDABA_CHECK_NEAR(SrgbToLinear(255), 1.0, 1e-12);
	DABDABA_CHECK_NEAR(SrgbToLinear(0), 0.0, 1e-12);
}

DABDABA_TEST(Appearance, EightClothingSlots)
{
	const char* Names[] = {"top", "bottom", "footwear", "outerwear", "head", "face", "wrist", "bag"};
	DABDABA_CHECK_EQ(ClothingSlotCount, 8);
	for (int Index = 0; Index < ClothingSlotCount; ++Index)
	{
		EClothingSlot Slot = EClothingSlot::Count;
		DABDABA_CHECK(ClothingSlotFromName(Names[Index], Slot));
		DABDABA_CHECK_EQ(static_cast<int>(Slot), Index);
		DABDABA_CHECK_EQ(std::string(ClothingSlotName(Slot)), std::string(Names[Index]));
	}
	EClothingSlot Slot = EClothingSlot::Count;
	DABDABA_CHECK(!ClothingSlotFromName("gloves", Slot));
}

DABDABA_TEST(Appearance, ValidAppearancePasses)
{
	const std::vector<std::string> Problems = ValidateAppearance(MakeValid(), FAppearanceLimits{}, MakeCatalog());
	DABDABA_CHECK_EQ(Problems.size(), static_cast<std::size_t>(0));
}

DABDABA_TEST(Appearance, RangesAreEnforced)
{
	const FAppearanceLimits Limits;
	const FAppearanceCatalog Catalog = MakeCatalog();
	FAppearance Bad = MakeValid();
	Bad.FacePreset = 24;
	Bad.SkinTone = -1;
	Bad.BodyType = 4;
	Bad.HeightCm = 230.0;
	Bad.AgeLines = 1.5;
	Bad.FaceSliders = {2.0, std::numeric_limits<double>::quiet_NaN()};
	const std::vector<std::string> Problems = ValidateAppearance(Bad, Limits, Catalog);
	DABDABA_CHECK(HasProblem(Problems, "face_preset_out_of_range"));
	DABDABA_CHECK(HasProblem(Problems, "skin_tone_out_of_range"));
	DABDABA_CHECK(HasProblem(Problems, "body_type_out_of_range"));
	DABDABA_CHECK(HasProblem(Problems, "height_out_of_range"));
	DABDABA_CHECK(HasProblem(Problems, "age_lines_out_of_range"));
	DABDABA_CHECK(HasProblem(Problems, "face_slider_out_of_range"));
	// Each reason appears once even with several bad sliders.
	int SliderReasons = 0;
	for (const std::string& Problem : Problems)
	{
		SliderReasons += Problem == "face_slider_out_of_range" ? 1 : 0;
	}
	DABDABA_CHECK_EQ(SliderReasons, 1);
}

DABDABA_TEST(Appearance, BodyProportionsMustBePlausible)
{
	const FAppearanceLimits Limits;
	FAppearance Thin = MakeValid();
	Thin.HeightCm = 200.0;
	Thin.WeightKg = 45.0; // BMI 11
	DABDABA_CHECK(HasProblem(ValidateAppearance(Thin, Limits, MakeCatalog()), "body_proportions_implausible"));
	DABDABA_CHECK_NEAR(BodyMassIndex(180.0, 81.0), 25.0, 1e-9);
	const FAppearance Fixed = SanitizeAppearance(Thin, Limits, MakeCatalog());
	DABDABA_CHECK_EQ(Fixed.HeightCm, 200.0);
	DABDABA_CHECK_NEAR(BodyMassIndex(Fixed.HeightCm, Fixed.WeightKg), 15.0, 1e-9);
	DABDABA_CHECK(ValidateAppearance(Fixed, Limits, MakeCatalog()).empty());
}

DABDABA_TEST(Appearance, CatalogIdsAndSlotsAreChecked)
{
	const FAppearanceLimits Limits;
	const FAppearanceCatalog Catalog = MakeCatalog();
	FAppearance Bad = MakeValid();
	Bad.Hair = "hair_mohawk_neon";
	Bad.FacialHair = "beard_unknown";
	Bad.Tattoos = {"tattoo_om_wrist", "tattoo_om_wrist", "tattoo_logo_brand"};
	Bad.Clothing[static_cast<std::size_t>(EClothingSlot::Top)] = "cloth_jeans";
	std::vector<std::string> Problems = ValidateAppearance(Bad, Limits, Catalog);
	DABDABA_CHECK(HasProblem(Problems, "unknown_hair"));
	DABDABA_CHECK(HasProblem(Problems, "unknown_facial_hair"));
	DABDABA_CHECK(HasProblem(Problems, "duplicate_tattoo"));
	DABDABA_CHECK(HasProblem(Problems, "unknown_tattoo"));
	DABDABA_CHECK(HasProblem(Problems, "clothing_wrong_slot"));

	const FAppearance Fixed = SanitizeAppearance(Bad, Limits, Catalog);
	DABDABA_CHECK(ValidateAppearance(Fixed, Limits, Catalog).empty());
	DABDABA_CHECK_EQ(Fixed.Tattoos.size(), static_cast<std::size_t>(1));
	DABDABA_CHECK(Fixed.FacialHair.empty());
	DABDABA_CHECK(Fixed.Clothing[static_cast<std::size_t>(EClothingSlot::Top)].empty());
	DABDABA_CHECK(Catalog.ClothingFits("gear_helmet", EClothingSlot::Head));
	DABDABA_CHECK(!Catalog.ClothingFits("gear_helmet", EClothingSlot::Top));
}

DABDABA_TEST(Appearance, TattooLimit)
{
	FAppearanceLimits Limits;
	Limits.MaxTattoos = 2;
	FAppearance Many = MakeValid();
	Many.Tattoos = {"tattoo_om_wrist", "tattoo_anchor_forearm", "tattoo_rose_shoulder"};
	DABDABA_CHECK(HasProblem(ValidateAppearance(Many, Limits, MakeCatalog()), "too_many_tattoos"));
	DABDABA_CHECK_EQ(SanitizeAppearance(Many, Limits, MakeCatalog()).Tattoos.size(), static_cast<std::size_t>(2));
}

DABDABA_TEST(Appearance, SanitizeClampsNumbers)
{
	FAppearance Wild = MakeValid();
	Wild.FacePreset = 99;
	Wild.SkinTone = -4;
	Wild.HeightCm = std::numeric_limits<double>::infinity();
	Wild.FaceSliders = {5.0, -5.0};
	const FAppearance Fixed = SanitizeAppearance(Wild, FAppearanceLimits{}, MakeCatalog());
	DABDABA_CHECK_EQ(Fixed.FacePreset, 23);
	DABDABA_CHECK_EQ(Fixed.SkinTone, 0);
	DABDABA_CHECK_EQ(Fixed.HeightCm, 145.0);
	DABDABA_CHECK_EQ(Fixed.FaceSliders[0], 1.0);
	DABDABA_CHECK_EQ(Fixed.FaceSliders[1], -1.0);
}
