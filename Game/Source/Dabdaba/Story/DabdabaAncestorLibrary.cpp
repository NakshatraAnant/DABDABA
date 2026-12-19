// Copyright DABDABA. All rights reserved.

#include "Story/DabdabaAncestorLibrary.h"

#include "Character/DabdabaCharacterData.h"
#include "Core/DabdabaContentSubsystem.h"
#include "Rules/AncestorRules.h"
#include "Story/DabdabaStoryTypes.h"

namespace DabdabaAncestorPrivate
{
	namespace Rules = dabdaba::rules::story;

	std::string ToStd(const FString& Text)
	{
		return std::string(TCHAR_TO_UTF8(*Text));
	}

	/** Morph weights by name, put into the order of the face sliders. Morphs that are not named weigh nothing. */
	std::vector<double> InSliderOrder(const TArray<FName>& Sliders, const TArray<FString>& Entries)
	{
		TMap<FName, float> Weights;
		for (const FString& Entry : Entries)
		{
			FName Morph;
			float Weight = 0.f;
			if (DabdabaCharacterData::ParseMorph(Entry, Morph, Weight))
			{
				Weights.Add(Morph, Weight);
			}
		}
		std::vector<double> Out;
		for (const FName Slider : Sliders)
		{
			Out.push_back(Weights.FindRef(Slider));
		}
		return Out;
	}

	Rules::FAncestorPreset ToPreset(const FDabdabaAncestorRow& Row, const TArray<FName>& Sliders)
	{
		Rules::FAncestorPreset Preset;
		Preset.Id = ToStd(Row.Id);
		Preset.Gender = ToStd(Row.Gender);
		Preset.bChild = Row.Body == TEXT("child");
		Preset.EraMorphs = InSliderOrder(Sliders, Row.EraMorphs);
		Preset.EraSkinTone = Row.EraSkinTone;
		Preset.HeightCm = Row.HeightCm;
		Preset.WeightKg = Row.WeightKg;
		Preset.Hair = ToStd(Row.Hair);
		Preset.HairColour = ToStd(Row.HairColour);
		Preset.FacialHair = ToStd(Row.FacialHair);
		Preset.AgeLines = Row.AgeLines;
		Preset.Outfit = ToStd(Row.Outfit);
		return Preset;
	}
}

namespace AncestorPrivate = DabdabaAncestorPrivate;

const FDabdabaAncestorRow* UDabdabaAncestorLibrary::FindAncestor(const UObject* WorldContext, FName AncestorId)
{
	const UDabdabaContentSubsystem* Content = DabdabaCharacterData::GetContent(WorldContext);
	return Content && !AncestorId.IsNone() ? Content->FindRow<FDabdabaAncestorRow>(DabdabaStoryTables::Ancestors, AncestorId) : nullptr;
}

dabdaba::rules::story::EGrammar UDabdabaAncestorLibrary::GrammarOfVoice(const UObject* WorldContext, FName VoiceId)
{
	const UDabdabaContentSubsystem* Content = DabdabaCharacterData::GetContent(WorldContext);
	const FDabdabaAppearanceRow* Voice = Content && !VoiceId.IsNone() ? Content->FindRow<FDabdabaAppearanceRow>(DabdabaCharacterTables::Appearance, VoiceId) : nullptr;
	return Voice && Voice->Slot == TEXT("masculine") ? dabdaba::rules::story::EGrammar::Masculine : dabdaba::rules::story::EGrammar::Feminine;
}

dabdaba::rules::story::EGrammar UDabdabaAncestorLibrary::GrammarOf(const UObject* WorldContext, FName VoiceId, FName AncestorId)
{
	const dabdaba::rules::story::EGrammar Hero = GrammarOfVoice(WorldContext, VoiceId);
	const FDabdabaAncestorRow* Row = FindAncestor(WorldContext, AncestorId);
	return Row ? dabdaba::rules::story::GrammarFor(AncestorPrivate::ToPreset(*Row, TArray<FName>()), Hero) : Hero;
}

bool UDabdabaAncestorLibrary::MakeAncestor(const UObject* WorldContext, const FDabdabaAppearance& Hero, FName AncestorId, FDabdabaAppearance& OutLook)
{
	const FDabdabaAncestorRow* Row = FindAncestor(WorldContext, AncestorId);
	if (!Row)
	{
		return false;
	}
	const TArray<FName> Sliders = UDabdabaAppearanceLibrary::GetFaceSliderNames(WorldContext);
	const FDabdabaAppearance Clean = UDabdabaAppearanceLibrary::SanitizeAppearance(WorldContext, Hero);
	TArray<FString> HeroPreset;
	for (const FDabdabaAppearanceRow& Option : UDabdabaAppearanceLibrary::GetOptions(WorldContext, TEXT("face_preset")))
	{
		if (Option.Index == Clean.FacePreset)
		{
			HeroPreset = Option.Morphs;
		}
	}
	OutLook = UDabdabaAppearanceLibrary::FromRules(dabdaba::rules::story::MakeAncestor(UDabdabaAppearanceLibrary::ToRules(Clean), GrammarOfVoice(WorldContext, Clean.Voice),
		AncestorPrivate::InSliderOrder(Sliders, HeroPreset), AncestorPrivate::ToPreset(*Row, Sliders), HeroShare));
	return true;
}
