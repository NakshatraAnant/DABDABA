// Copyright DABDABA. All rights reserved.

#include "Rules/AppearanceRules.h"

#include <cmath>

namespace dabdaba::rules
{
	namespace
	{
		constexpr std::array<const char*, ClothingSlotCount> SlotNames{"top", "bottom", "footwear", "outerwear", "head", "face", "wrist", "bag"};

		int HexDigit(char C)
		{
			if (C >= '0' && C <= '9')
			{
				return C - '0';
			}
			if (C >= 'a' && C <= 'f')
			{
				return C - 'a' + 10;
			}
			if (C >= 'A' && C <= 'F')
			{
				return C - 'A' + 10;
			}
			return -1;
		}
	}

	bool ClothingSlotFromName(const std::string& Name, EClothingSlot& Out)
	{
		for (int Index = 0; Index < ClothingSlotCount; ++Index)
		{
			if (Name == SlotNames[static_cast<std::size_t>(Index)])
			{
				Out = static_cast<EClothingSlot>(Index);
				return true;
			}
		}
		return false;
	}

	const char* ClothingSlotName(EClothingSlot Slot)
	{
		const int Index = static_cast<int>(Slot);
		return Index >= 0 && Index < ClothingSlotCount ? SlotNames[static_cast<std::size_t>(Index)] : "";
	}

	bool FAppearanceCatalog::ClothingFits(const std::string& ItemId, EClothingSlot Slot) const
	{
		for (const auto& Entry : Clothing)
		{
			if (Entry.first == ItemId && Entry.second == Slot)
			{
				return true;
			}
		}
		return false;
	}

	double BodyMassIndex(double HeightCm, double WeightKg)
	{
		const double Metres = HeightCm / 100.0;
		return Metres > 0.0 ? WeightKg / (Metres * Metres) : 0.0;
	}

	std::vector<std::string> ValidateAppearance(const FAppearance& Appearance, const FAppearanceLimits& Limits, const FAppearanceCatalog& Catalog)
	{
		std::vector<std::string> Problems;
		auto Check = [&Problems](bool bOk, const char* Reason)
		{
			if (!bOk)
			{
				Problems.emplace_back(Reason);
			}
		};
		Check(Appearance.FacePreset >= 0 && Appearance.FacePreset < Limits.FacePresets, "face_preset_out_of_range");
		Check(Appearance.SkinTone >= 0 && Appearance.SkinTone < Limits.SkinTones, "skin_tone_out_of_range");
		Check(Appearance.BodyType >= 0 && Appearance.BodyType < Limits.BodyTypes, "body_type_out_of_range");
		Check(Appearance.HeightCm >= Limits.HeightMinCm && Appearance.HeightCm <= Limits.HeightMaxCm, "height_out_of_range");
		Check(Appearance.WeightKg >= Limits.WeightMinKg && Appearance.WeightKg <= Limits.WeightMaxKg, "weight_out_of_range");
		const double Bmi = BodyMassIndex(Appearance.HeightCm, Appearance.WeightKg);
		Check(Bmi >= Limits.BmiMin && Bmi <= Limits.BmiMax, "body_proportions_implausible");
		Check(!Appearance.Hair.empty() && Catalog.Hair.count(Appearance.Hair) > 0, "unknown_hair");
		Check(Appearance.HairColour.empty() || Catalog.HairColours.count(Appearance.HairColour) > 0, "unknown_hair_colour");
		Check(Appearance.FacialHair.empty() || Catalog.FacialHair.count(Appearance.FacialHair) > 0, "unknown_facial_hair");
		// Characters made before the story campaign have no mark or voice; SanitizeAppearance gives them the first ones.
		Check(Appearance.MarkShape.empty() || Catalog.MarkShapes.count(Appearance.MarkShape) > 0, "unknown_family_mark");
		Check(Appearance.MarkSite.empty() || Catalog.MarkSites.count(Appearance.MarkSite) > 0, "unknown_family_mark");
		Check(Appearance.Voice.empty() || Catalog.Voices.count(Appearance.Voice) > 0, "unknown_voice");
		Check(static_cast<int>(Appearance.Tattoos.size()) <= Limits.MaxTattoos, "too_many_tattoos");
		std::set<std::string> SeenTattoos;
		for (const std::string& Tattoo : Appearance.Tattoos)
		{
			Check(Catalog.Tattoos.count(Tattoo) > 0, "unknown_tattoo");
			Check(SeenTattoos.insert(Tattoo).second, "duplicate_tattoo");
		}
		Check(Appearance.AgeLines >= 0.0 && Appearance.AgeLines <= 1.0, "age_lines_out_of_range");
		Check(static_cast<int>(Appearance.FaceSliders.size()) <= Limits.MaxFaceSliders, "too_many_face_sliders");
		for (double Slider : Appearance.FaceSliders)
		{
			Check(std::isfinite(Slider) && Slider >= Limits.SliderMin && Slider <= Limits.SliderMax, "face_slider_out_of_range");
		}
		for (int Index = 0; Index < ClothingSlotCount; ++Index)
		{
			const std::string& Item = Appearance.Clothing[static_cast<std::size_t>(Index)];
			Check(Item.empty() || Catalog.ClothingFits(Item, static_cast<EClothingSlot>(Index)), "clothing_wrong_slot");
		}
		// One reason per kind is enough for the UI and keeps the response small.
		std::vector<std::string> Unique;
		for (const std::string& Problem : Problems)
		{
			bool bSeen = false;
			for (const std::string& Existing : Unique)
			{
				bSeen = bSeen || Existing == Problem;
			}
			if (!bSeen)
			{
				Unique.push_back(Problem);
			}
		}
		return Unique;
	}

	FAppearance SanitizeAppearance(const FAppearance& Appearance, const FAppearanceLimits& Limits, const FAppearanceCatalog& Catalog)
	{
		FAppearance Out = Appearance;
		Out.FacePreset = Clamp(Out.FacePreset, 0, Limits.FacePresets - 1);
		Out.SkinTone = Clamp(Out.SkinTone, 0, Limits.SkinTones - 1);
		Out.BodyType = Clamp(Out.BodyType, 0, Limits.BodyTypes - 1);
		Out.HeightCm = std::isfinite(Out.HeightCm) ? Clamp(Out.HeightCm, Limits.HeightMinCm, Limits.HeightMaxCm) : Limits.HeightMinCm;
		Out.WeightKg = std::isfinite(Out.WeightKg) ? Clamp(Out.WeightKg, Limits.WeightMinKg, Limits.WeightMaxKg) : Limits.WeightMinKg;
		// Keep the height the player chose and move the weight into the plausible BMI range.
		const double Metres = Out.HeightCm / 100.0;
		Out.WeightKg = Clamp(Out.WeightKg, Limits.BmiMin * Metres * Metres, Limits.BmiMax * Metres * Metres);
		Out.WeightKg = Clamp(Out.WeightKg, Limits.WeightMinKg, Limits.WeightMaxKg);
		Out.AgeLines = std::isfinite(Out.AgeLines) ? Clamp(Out.AgeLines, 0.0, 1.0) : 0.0;
		if (Catalog.Hair.count(Out.Hair) == 0)
		{
			Out.Hair = Catalog.Hair.empty() ? std::string() : *Catalog.Hair.begin();
		}
		if (!Out.HairColour.empty() && Catalog.HairColours.count(Out.HairColour) == 0)
		{
			Out.HairColour.clear();
		}
		if (!Out.FacialHair.empty() && Catalog.FacialHair.count(Out.FacialHair) == 0)
		{
			Out.FacialHair.clear();
		}
		const auto OrFirst = [](std::string& Id, const std::set<std::string>& Known)
		{
			if (Known.count(Id) == 0)
			{
				Id = Known.empty() ? std::string() : *Known.begin();
			}
		};
		OrFirst(Out.MarkShape, Catalog.MarkShapes);
		OrFirst(Out.MarkSite, Catalog.MarkSites);
		OrFirst(Out.Voice, Catalog.Voices);
		std::vector<std::string> Tattoos;
		std::set<std::string> Seen;
		for (const std::string& Tattoo : Out.Tattoos)
		{
			if (static_cast<int>(Tattoos.size()) < Limits.MaxTattoos && Catalog.Tattoos.count(Tattoo) > 0 && Seen.insert(Tattoo).second)
			{
				Tattoos.push_back(Tattoo);
			}
		}
		Out.Tattoos = Tattoos;
		if (static_cast<int>(Out.FaceSliders.size()) > Limits.MaxFaceSliders)
		{
			Out.FaceSliders.resize(static_cast<std::size_t>(Limits.MaxFaceSliders));
		}
		for (double& Slider : Out.FaceSliders)
		{
			Slider = std::isfinite(Slider) ? Clamp(Slider, Limits.SliderMin, Limits.SliderMax) : 0.0;
		}
		for (int Index = 0; Index < ClothingSlotCount; ++Index)
		{
			std::string& Item = Out.Clothing[static_cast<std::size_t>(Index)];
			if (!Item.empty() && !Catalog.ClothingFits(Item, static_cast<EClothingSlot>(Index)))
			{
				Item.clear();
			}
		}
		return Out;
	}

	bool ParseHexColour(const std::string& Hex, FRgb& Out)
	{
		if (Hex.size() != 7 || Hex[0] != '#')
		{
			return false;
		}
		int Values[6] = {};
		for (std::size_t Index = 0; Index < 6; ++Index)
		{
			Values[Index] = HexDigit(Hex[Index + 1]);
			if (Values[Index] < 0)
			{
				return false;
			}
		}
		Out.R = Values[0] * 16 + Values[1];
		Out.G = Values[2] * 16 + Values[3];
		Out.B = Values[4] * 16 + Values[5];
		return true;
	}

	double SrgbToLinear(int Channel)
	{
		const double C = static_cast<double>(Clamp(Channel, 0, 255)) / 255.0;
		return C <= 0.04045 ? C / 12.92 : std::pow((C + 0.055) / 1.055, 2.4);
	}

	double RelativeLuminance(const FRgb& Colour)
	{
		return 0.2126 * SrgbToLinear(Colour.R) + 0.7152 * SrgbToLinear(Colour.G) + 0.0722 * SrgbToLinear(Colour.B);
	}
}
