// Copyright DABDABA. All rights reserved.

#include "Character/DabdabaCharacterData.h"

#include "Core/DabdabaContentSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"

DEFINE_LOG_CATEGORY(LogDabdabaCharacter);

DABDABA_REGISTER_CONTENT_TABLE("Needs", FDabdabaNeedRow, "Needs.json");
DABDABA_REGISTER_CONTENT_TABLE("Injuries", FDabdabaInjuryRow, "Injuries.json");
DABDABA_REGISTER_CONTENT_TABLE("CrashBands", FDabdabaCrashBandRow, "CrashBands.json");
DABDABA_REGISTER_CONTENT_TABLE("InjurySettings", FDabdabaInjurySettingRow, "InjurySettings.json");
DABDABA_REGISTER_CONTENT_TABLE("Appearance", FDabdabaAppearanceRow, "Appearance.json");
DABDABA_REGISTER_CONTENT_TABLE("CharacterEconomy", FDabdabaCharacterEconomyRow, "EconomyRules.json");

namespace DabdabaCharacterData
{
	using namespace dabdaba::rules;
	namespace injury = dabdaba::rules::injury;

	namespace
	{
		const UDataTable* Table(const UDabdabaContentSubsystem* Content, FName TableId)
		{
			const UDataTable* Found = Content ? Content->GetTable(TableId) : nullptr;
			if (!Found)
			{
				static TSet<FName> Warned;
				if (!Warned.Contains(TableId))
				{
					Warned.Add(TableId);
					UE_LOG(LogDabdabaCharacter, Warning, TEXT("Content table %s is not loaded; using the rules defaults"), *TableId.ToString());
				}
			}
			return Found;
		}

		FNeedEffectLevel Level(float Stamina, float Regen, float Blur, float Reaction, float Driving, bool bNpc, bool bJob)
		{
			FNeedEffectLevel Out;
			Out.StaminaMaxMultiplier = Stamina;
			Out.StaminaRegenMultiplier = Regen;
			Out.EdgeBlur = Blur;
			Out.ReactionDelaySeconds = Reaction;
			Out.DrivingBlur = Driving;
			Out.bNpcReacts = bNpc;
			Out.bJobRefusal = bJob;
			return Out;
		}
	}

	UDabdabaContentSubsystem* GetContent(const UObject* WorldContext)
	{
		const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
		UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		return GameInstance ? GameInstance->GetSubsystem<UDabdabaContentSubsystem>() : nullptr;
	}

	FNeedsConfig BuildNeedsConfig(const UDabdabaContentSubsystem* Content)
	{
		FNeedsConfig Config = MakeDefaultNeedsConfig();
		const UDataTable* Needs = Table(Content, DabdabaCharacterTables::Needs);
		if (!Needs)
		{
			return Config;
		}
		static const TCHAR* const Ids[NeedCount] = {TEXT("hunger"), TEXT("thirst"), TEXT("energy"), TEXT("hygiene")};
		for (int32 Index = 0; Index < NeedCount; ++Index)
		{
			const FDabdabaNeedRow* Row = Needs->FindRow<FDabdabaNeedRow>(Ids[Index], TEXT("BuildNeedsConfig"), false);
			if (!Row)
			{
				UE_LOG(LogDabdabaCharacter, Error, TEXT("needs.json has no row '%s'"), Ids[Index]);
				continue;
			}
			FNeedConfig& Need = Config.Needs[static_cast<std::size_t>(Index)];
			Need.DrainRealSeconds = Row->DrainRealSeconds;
			Need.HeatDrainMultiplier = Row->HeatDrainMultiplier;
			Need.ExertionDrainMultiplier = Row->ExertionDrainMultiplier;
			Need.SleepDrainMultiplier = Row->SleepDrainMultiplier;
			Need.SleepRestoreRealSeconds = Row->SleepRestoreRealSeconds;
			Need.LowThreshold = Row->LowThreshold;
			Need.CriticalThreshold = Row->CriticalThreshold;
			Need.Low = Level(Row->LowStaminaMaxMultiplier, Row->LowStaminaRegenMultiplier, Row->LowEdgeBlur, Row->LowReactionDelayS, Row->LowDrivingBlur, Row->bLowNpcReacts, Row->bLowJobRefusal);
			Need.Critical = Level(Row->CriticalStaminaMaxMultiplier, Row->CriticalStaminaRegenMultiplier, Row->CriticalEdgeBlur, Row->CriticalReactionDelayS, Row->CriticalDrivingBlur, Row->bCriticalNpcReacts, Row->bCriticalJobRefusal);
			Need.HealthLossPerMinuteAtZero = Row->HealthLossPerMinuteAtZero;
		}
		return Config;
	}

	float GetHeatThresholdC(const UDabdabaContentSubsystem* Content)
	{
		const UDataTable* Needs = Table(Content, DabdabaCharacterTables::Needs);
		const FDabdabaNeedRow* Thirst = Needs ? Needs->FindRow<FDabdabaNeedRow>(TEXT("thirst"), TEXT("GetHeatThresholdC"), false) : nullptr;
		return Thirst ? Thirst->HeatThresholdC : FDabdabaNeedRow().HeatThresholdC;
	}

	float GetInjurySetting(const UDabdabaContentSubsystem* Content, FName Id, float Default)
	{
		const UDataTable* Settings = Table(Content, DabdabaCharacterTables::InjurySettings);
		const FDabdabaInjurySettingRow* Row = Settings ? Settings->FindRow<FDabdabaInjurySettingRow>(Id, TEXT("GetInjurySetting"), false) : nullptr;
		return Row ? Row->Value : Default;
	}

	FString GetInjurySettingText(const UDabdabaContentSubsystem* Content, FName Id, const FString& Default)
	{
		const UDataTable* Settings = Table(Content, DabdabaCharacterTables::InjurySettings);
		const FDabdabaInjurySettingRow* Row = Settings ? Settings->FindRow<FDabdabaInjurySettingRow>(Id, TEXT("GetInjurySettingText"), false) : nullptr;
		return Row && !Row->Text.IsEmpty() ? Row->Text : Default;
	}

	const FDabdabaInjuryRow* FindInjuryRow(const UDabdabaContentSubsystem* Content, FName Id)
	{
		const UDataTable* Injuries = Table(Content, DabdabaCharacterTables::Injuries);
		return Injuries ? Injuries->FindRow<FDabdabaInjuryRow>(Id, TEXT("FindInjuryRow"), false) : nullptr;
	}

	injury::FInjuryTuning BuildInjuryTuning(const UDabdabaContentSubsystem* Content)
	{
		injury::FInjuryTuning Tuning;
		if (const FDabdabaInjuryRow* Minor = FindInjuryRow(Content, TEXT("bleeding_minor")))
		{
			Tuning.MinorBleedHealthPerSecond = Minor->HealthPerSecond;
		}
		if (const FDabdabaInjuryRow* Severe = FindInjuryRow(Content, TEXT("bleeding_severe")))
		{
			Tuning.SevereBleedHealthPerSecond = Severe->HealthPerSecond;
		}
		Tuning.SevereBleedDamage = GetInjurySetting(Content, TEXT("severe_bleed_damage"), static_cast<float>(Tuning.SevereBleedDamage));
		Tuning.HeadInjuryDamage = GetInjurySetting(Content, TEXT("head_injury_damage"), static_cast<float>(Tuning.HeadInjuryDamage));
		Tuning.BloodLossPerHealth = GetInjurySetting(Content, TEXT("blood_loss_per_health"), static_cast<float>(Tuning.BloodLossPerHealth));
		Tuning.DownedHealth = GetInjurySetting(Content, TEXT("downed_health"), static_cast<float>(Tuning.DownedHealth));
		Tuning.CollapseBloodVolume = GetInjurySetting(Content, TEXT("collapse_blood_volume"), static_cast<float>(Tuning.CollapseBloodVolume));
		Tuning.SurgeryBloodVolume = GetInjurySetting(Content, TEXT("surgery_blood_volume"), static_cast<float>(Tuning.SurgeryBloodVolume));
		Tuning.ArmourFractureMultiplier = GetInjurySetting(Content, TEXT("armour_fracture_multiplier"), static_cast<float>(Tuning.ArmourFractureMultiplier));
		return Tuning;
	}

	std::vector<injury::FCrashBand> BuildCrashBands(const UDabdabaContentSubsystem* Content)
	{
		const UDataTable* Bands = Table(Content, DabdabaCharacterTables::CrashBands);
		if (!Bands)
		{
			return injury::MakeDefaultCrashBands();
		}
		std::vector<injury::FCrashBand> Out;
		Bands->ForeachRow<FDabdabaCrashBandRow>(TEXT("BuildCrashBands"), [&Out](const FName&, const FDabdabaCrashBandRow& Row)
		{
			injury::FCrashBand Band;
			Band.Exposure = Row.Exposure.Equals(TEXT("enclosed"), ESearchCase::IgnoreCase) ? injury::ECrashExposure::Enclosed : injury::ECrashExposure::Open;
			Band.MinSpeedKmh = Row.MinSpeedKmh;
			Band.HeadDamage = Row.HeadDamage;
			Band.TorsoDamage = Row.TorsoDamage;
			Band.LimbDamage = Row.LimbDamage;
			Band.LimbHits = FMath::Clamp(Row.LimbHits, 0, 4);
			Band.BleedChance = Row.BleedChance;
			Band.FractureChance = Row.FractureChance;
			Band.HeadInjuryChance = Row.HeadInjuryChance;
			Band.HelmetHeadDamageMultiplier = Row.HelmetHeadDamageMultiplier;
			Band.HelmetHeadInjuryMultiplier = Row.HelmetHeadInjuryMultiplier;
			Band.SeatbeltDamageMultiplier = Row.SeatbeltDamageMultiplier;
			Band.SeatbeltHeadInjuryMultiplier = Row.SeatbeltHeadInjuryMultiplier;
			Out.push_back(Band);
		});
		return Out;
	}

	injury::FTreatmentItems BuildTreatmentItems(const UDabdabaContentSubsystem* Content)
	{
		injury::FTreatmentItems Items;
		auto ItemOf = [Content](const TCHAR* InjuryId, std::string& Target)
		{
			if (const FDabdabaInjuryRow* Row = FindInjuryRow(Content, InjuryId))
			{
				if (!Row->TreatmentItem.IsEmpty())
				{
					Target = TCHAR_TO_UTF8(*Row->TreatmentItem);
				}
			}
		};
		ItemOf(TEXT("collapse"), Items.Emergency);
		ItemOf(TEXT("bleeding_minor"), Items.Wound);
		ItemOf(TEXT("fracture_leg"), Items.Fracture);
		ItemOf(TEXT("head_injury"), Items.HeadInjury);
		Items.Surgery = TCHAR_TO_UTF8(*GetInjurySettingText(Content, TEXT("surgery_item"), UTF8_TO_TCHAR(Items.Surgery.c_str())));
		Items.Ambulance = TCHAR_TO_UTF8(*GetInjurySettingText(Content, TEXT("ambulance_item"), UTF8_TO_TCHAR(Items.Ambulance.c_str())));
		return Items;
	}

	const FDabdabaCharacterEconomyRow& GetEconomy(const UDabdabaContentSubsystem* Content)
	{
		static const FDabdabaCharacterEconomyRow Fallback;
		const UDataTable* Economy = Table(Content, DabdabaCharacterTables::CharacterEconomy);
		const FDabdabaCharacterEconomyRow* Row = Economy ? Economy->FindRow<FDabdabaCharacterEconomyRow>(TEXT("default"), TEXT("GetEconomy"), false) : nullptr;
		return Row ? *Row : Fallback;
	}

	FXpCurve BuildXpCurve(const UDabdabaContentSubsystem* Content)
	{
		const FDabdabaCharacterEconomyRow& Economy = GetEconomy(Content);
		FXpCurve Curve;
		Curve.MaxLevel = FMath::Clamp(Economy.ProgressionMaxLevel, 2, 1000);
		if (!Economy.ProgressionXpCurve.IsEmpty() && !ParseXpCurve(TCHAR_TO_UTF8(*Economy.ProgressionXpCurve), Curve))
		{
			UE_LOG(LogDabdabaCharacter, Error, TEXT("economy.json xp_curve '%s' has an unknown shape; using the default curve"), *Economy.ProgressionXpCurve);
		}
		return Curve;
	}

	FSkillConfig BuildSkillConfig(const UDabdabaContentSubsystem* Content)
	{
		const FDabdabaCharacterEconomyRow& Economy = GetEconomy(Content);
		FSkillConfig Config;
		Config.SkillMax = Economy.ProgressionSkillMax > 0.f ? Economy.ProgressionSkillMax : Config.SkillMax;
		Config.PerkCapPercent = Economy.ProgressionSkillPerkCapPercent;
		if (Economy.ProgressionSkillGainPerXp > 0.f)
		{
			Config.GainPerXp = Economy.ProgressionSkillGainPerXp;
		}
		return Config;
	}

	FReputationConfig BuildReputationConfig(const UDabdabaContentSubsystem* Content)
	{
		const FDabdabaCharacterEconomyRow& Economy = GetEconomy(Content);
		FReputationConfig Config;
		Config.Min = Economy.ProgressionReputationMin;
		Config.Max = Economy.ProgressionReputationMax;
		return Config;
	}

	TArray<const FDabdabaAppearanceRow*> GetAppearanceOptions(const UDabdabaContentSubsystem* Content, const FString& Kind)
	{
		TArray<const FDabdabaAppearanceRow*> Out;
		if (const UDataTable* Options = Table(Content, DabdabaCharacterTables::Appearance))
		{
			Options->ForeachRow<FDabdabaAppearanceRow>(TEXT("GetAppearanceOptions"), [&Out, &Kind](const FName&, const FDabdabaAppearanceRow& Row)
			{
				if (Row.Kind == Kind)
				{
					Out.Add(&Row);
				}
			});
		}
		Out.Sort([](const FDabdabaAppearanceRow& A, const FDabdabaAppearanceRow& B) { return A.Index < B.Index; });
		return Out;
	}

	FAppearanceLimits BuildAppearanceLimits(const UDabdabaContentSubsystem* Content)
	{
		FAppearanceLimits Limits;
		const UDataTable* Options = Table(Content, DabdabaCharacterTables::Appearance);
		if (!Options)
		{
			return Limits;
		}
		Limits.FacePresets = GetAppearanceOptions(Content, TEXT("face_preset")).Num();
		Limits.SkinTones = GetAppearanceOptions(Content, TEXT("skin_tone")).Num();
		Limits.BodyTypes = GetAppearanceOptions(Content, TEXT("body_type")).Num();
		auto Param = [Options](const TCHAR* Id) { return Options->FindRow<FDabdabaAppearanceRow>(Id, TEXT("BuildAppearanceLimits"), false); };
		if (const FDabdabaAppearanceRow* Height = Param(TEXT("param_height_cm")))
		{
			Limits.HeightMinCm = Height->Min;
			Limits.HeightMaxCm = Height->Max;
		}
		if (const FDabdabaAppearanceRow* Weight = Param(TEXT("param_weight_kg")))
		{
			Limits.WeightMinKg = Weight->Min;
			Limits.WeightMaxKg = Weight->Max;
		}
		if (const FDabdabaAppearanceRow* Bmi = Param(TEXT("param_bmi")))
		{
			Limits.BmiMin = Bmi->Min;
			Limits.BmiMax = Bmi->Max;
		}
		if (const FDabdabaAppearanceRow* Slider = Param(TEXT("param_face_slider")))
		{
			Limits.SliderMin = Slider->Min;
			Limits.SliderMax = Slider->Max;
		}
		if (const FDabdabaAppearanceRow* Tattoos = Param(TEXT("param_tattoos")))
		{
			Limits.MaxTattoos = FMath::RoundToInt(Tattoos->Max);
		}
		return Limits;
	}

	FAppearanceCatalog BuildAppearanceCatalog(const UDabdabaContentSubsystem* Content)
	{
		FAppearanceCatalog Catalog;
		auto Ids = [Content](const TCHAR* Kind, std::set<std::string>& Target)
		{
			for (const FDabdabaAppearanceRow* Row : GetAppearanceOptions(Content, Kind))
			{
				Target.insert(TCHAR_TO_UTF8(*Row->Id));
			}
		};
		Ids(TEXT("hair"), Catalog.Hair);
		Ids(TEXT("hair_colour"), Catalog.HairColours);
		Ids(TEXT("facial_hair"), Catalog.FacialHair);
		Ids(TEXT("tattoo"), Catalog.Tattoos);
		Ids(TEXT("mark_shape"), Catalog.MarkShapes);
		Ids(TEXT("mark_site"), Catalog.MarkSites);
		Ids(TEXT("voice"), Catalog.Voices);
		for (const FDabdabaAppearanceRow* Row : GetAppearanceOptions(Content, TEXT("clothing")))
		{
			EClothingSlot Slot = EClothingSlot::Count;
			if (ClothingSlotFromName(TCHAR_TO_UTF8(*Row->Slot), Slot))
			{
				Catalog.Clothing.emplace_back(TCHAR_TO_UTF8(*Row->Id), Slot);
			}
		}
		return Catalog;
	}

	bool ParseMorph(const FString& Entry, FName& OutName, float& OutWeight)
	{
		FString Name;
		FString Value;
		if (!Entry.Split(TEXT("="), &Name, &Value) || Name.IsEmpty())
		{
			return false;
		}
		Value.TrimStartAndEndInline();
		if (Value == TEXT("low"))
		{
			OutWeight = -1.f;
		}
		else if (Value == TEXT("high"))
		{
			OutWeight = 1.f;
		}
		else if (Value.IsNumeric())
		{
			OutWeight = FCString::Atof(*Value);
		}
		else
		{
			return false;
		}
		OutName = FName(*Name.TrimStartAndEnd());
		return true;
	}

	injury::EBodyPart ToRules(EDabdabaBodyPart Part)
	{
		return static_cast<injury::EBodyPart>(static_cast<int32>(Part));
	}

	EDabdabaBodyPart FromRules(injury::EBodyPart Part)
	{
		return static_cast<EDabdabaBodyPart>(FMath::Clamp(static_cast<int32>(Part), 0, injury::BodyPartCount - 1));
	}

	EDabdabaBleedSeverity FromRules(injury::EBleedSeverity Severity)
	{
		return static_cast<EDabdabaBleedSeverity>(static_cast<int32>(Severity));
	}

	injury::EBleedSeverity ToRules(EDabdabaBleedSeverity Severity)
	{
		return static_cast<injury::EBleedSeverity>(static_cast<int32>(Severity));
	}

	injury::EDamageKind ToRules(EDabdabaDamageKind Kind)
	{
		return static_cast<injury::EDamageKind>(static_cast<int32>(Kind));
	}
}
