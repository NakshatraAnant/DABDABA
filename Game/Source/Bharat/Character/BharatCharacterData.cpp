// Copyright [Working title]. All rights reserved.

#include "Character/BharatCharacterData.h"

#include "Core/BharatContentSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"

DEFINE_LOG_CATEGORY(LogBharatCharacter);

BHARAT_REGISTER_CONTENT_TABLE("Needs", FBharatNeedRow, "Needs.json");
BHARAT_REGISTER_CONTENT_TABLE("Injuries", FBharatInjuryRow, "Injuries.json");
BHARAT_REGISTER_CONTENT_TABLE("CrashBands", FBharatCrashBandRow, "CrashBands.json");
BHARAT_REGISTER_CONTENT_TABLE("InjurySettings", FBharatInjurySettingRow, "InjurySettings.json");
BHARAT_REGISTER_CONTENT_TABLE("Appearance", FBharatAppearanceRow, "Appearance.json");
BHARAT_REGISTER_CONTENT_TABLE("CharacterEconomy", FBharatCharacterEconomyRow, "EconomyRules.json");

namespace BharatCharacterData
{
	using namespace bharat::rules;
	namespace injury = bharat::rules::injury;

	namespace
	{
		const UDataTable* Table(const UBharatContentSubsystem* Content, FName TableId)
		{
			const UDataTable* Found = Content ? Content->GetTable(TableId) : nullptr;
			if (!Found)
			{
				static TSet<FName> Warned;
				if (!Warned.Contains(TableId))
				{
					Warned.Add(TableId);
					UE_LOG(LogBharatCharacter, Warning, TEXT("Content table %s is not loaded; using the rules defaults"), *TableId.ToString());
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

	UBharatContentSubsystem* GetContent(const UObject* WorldContext)
	{
		const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
		UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		return GameInstance ? GameInstance->GetSubsystem<UBharatContentSubsystem>() : nullptr;
	}

	FNeedsConfig BuildNeedsConfig(const UBharatContentSubsystem* Content)
	{
		FNeedsConfig Config = MakeDefaultNeedsConfig();
		const UDataTable* Needs = Table(Content, BharatCharacterTables::Needs);
		if (!Needs)
		{
			return Config;
		}
		static const TCHAR* const Ids[NeedCount] = {TEXT("hunger"), TEXT("thirst"), TEXT("energy"), TEXT("hygiene")};
		for (int32 Index = 0; Index < NeedCount; ++Index)
		{
			const FBharatNeedRow* Row = Needs->FindRow<FBharatNeedRow>(Ids[Index], TEXT("BuildNeedsConfig"), false);
			if (!Row)
			{
				UE_LOG(LogBharatCharacter, Error, TEXT("needs.json has no row '%s'"), Ids[Index]);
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

	float GetHeatThresholdC(const UBharatContentSubsystem* Content)
	{
		const UDataTable* Needs = Table(Content, BharatCharacterTables::Needs);
		const FBharatNeedRow* Thirst = Needs ? Needs->FindRow<FBharatNeedRow>(TEXT("thirst"), TEXT("GetHeatThresholdC"), false) : nullptr;
		return Thirst ? Thirst->HeatThresholdC : FBharatNeedRow().HeatThresholdC;
	}

	float GetInjurySetting(const UBharatContentSubsystem* Content, FName Id, float Default)
	{
		const UDataTable* Settings = Table(Content, BharatCharacterTables::InjurySettings);
		const FBharatInjurySettingRow* Row = Settings ? Settings->FindRow<FBharatInjurySettingRow>(Id, TEXT("GetInjurySetting"), false) : nullptr;
		return Row ? Row->Value : Default;
	}

	FString GetInjurySettingText(const UBharatContentSubsystem* Content, FName Id, const FString& Default)
	{
		const UDataTable* Settings = Table(Content, BharatCharacterTables::InjurySettings);
		const FBharatInjurySettingRow* Row = Settings ? Settings->FindRow<FBharatInjurySettingRow>(Id, TEXT("GetInjurySettingText"), false) : nullptr;
		return Row && !Row->Text.IsEmpty() ? Row->Text : Default;
	}

	const FBharatInjuryRow* FindInjuryRow(const UBharatContentSubsystem* Content, FName Id)
	{
		const UDataTable* Injuries = Table(Content, BharatCharacterTables::Injuries);
		return Injuries ? Injuries->FindRow<FBharatInjuryRow>(Id, TEXT("FindInjuryRow"), false) : nullptr;
	}

	injury::FInjuryTuning BuildInjuryTuning(const UBharatContentSubsystem* Content)
	{
		injury::FInjuryTuning Tuning;
		if (const FBharatInjuryRow* Minor = FindInjuryRow(Content, TEXT("bleeding_minor")))
		{
			Tuning.MinorBleedHealthPerSecond = Minor->HealthPerSecond;
		}
		if (const FBharatInjuryRow* Severe = FindInjuryRow(Content, TEXT("bleeding_severe")))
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

	std::vector<injury::FCrashBand> BuildCrashBands(const UBharatContentSubsystem* Content)
	{
		const UDataTable* Bands = Table(Content, BharatCharacterTables::CrashBands);
		if (!Bands)
		{
			return injury::MakeDefaultCrashBands();
		}
		std::vector<injury::FCrashBand> Out;
		Bands->ForeachRow<FBharatCrashBandRow>(TEXT("BuildCrashBands"), [&Out](const FName&, const FBharatCrashBandRow& Row)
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

	injury::FTreatmentItems BuildTreatmentItems(const UBharatContentSubsystem* Content)
	{
		injury::FTreatmentItems Items;
		auto ItemOf = [Content](const TCHAR* InjuryId, std::string& Target)
		{
			if (const FBharatInjuryRow* Row = FindInjuryRow(Content, InjuryId))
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

	const FBharatCharacterEconomyRow& GetEconomy(const UBharatContentSubsystem* Content)
	{
		static const FBharatCharacterEconomyRow Fallback;
		const UDataTable* Economy = Table(Content, BharatCharacterTables::CharacterEconomy);
		const FBharatCharacterEconomyRow* Row = Economy ? Economy->FindRow<FBharatCharacterEconomyRow>(TEXT("default"), TEXT("GetEconomy"), false) : nullptr;
		return Row ? *Row : Fallback;
	}

	FXpCurve BuildXpCurve(const UBharatContentSubsystem* Content)
	{
		const FBharatCharacterEconomyRow& Economy = GetEconomy(Content);
		FXpCurve Curve;
		Curve.MaxLevel = FMath::Clamp(Economy.ProgressionMaxLevel, 2, 1000);
		if (!Economy.ProgressionXpCurve.IsEmpty() && !ParseXpCurve(TCHAR_TO_UTF8(*Economy.ProgressionXpCurve), Curve))
		{
			UE_LOG(LogBharatCharacter, Error, TEXT("economy.json xp_curve '%s' has an unknown shape; using the default curve"), *Economy.ProgressionXpCurve);
		}
		return Curve;
	}

	FSkillConfig BuildSkillConfig(const UBharatContentSubsystem* Content)
	{
		const FBharatCharacterEconomyRow& Economy = GetEconomy(Content);
		FSkillConfig Config;
		Config.SkillMax = Economy.ProgressionSkillMax > 0.f ? Economy.ProgressionSkillMax : Config.SkillMax;
		Config.PerkCapPercent = Economy.ProgressionSkillPerkCapPercent;
		if (Economy.ProgressionSkillGainPerXp > 0.f)
		{
			Config.GainPerXp = Economy.ProgressionSkillGainPerXp;
		}
		return Config;
	}

	FReputationConfig BuildReputationConfig(const UBharatContentSubsystem* Content)
	{
		const FBharatCharacterEconomyRow& Economy = GetEconomy(Content);
		FReputationConfig Config;
		Config.Min = Economy.ProgressionReputationMin;
		Config.Max = Economy.ProgressionReputationMax;
		return Config;
	}

	TArray<const FBharatAppearanceRow*> GetAppearanceOptions(const UBharatContentSubsystem* Content, const FString& Kind)
	{
		TArray<const FBharatAppearanceRow*> Out;
		if (const UDataTable* Options = Table(Content, BharatCharacterTables::Appearance))
		{
			Options->ForeachRow<FBharatAppearanceRow>(TEXT("GetAppearanceOptions"), [&Out, &Kind](const FName&, const FBharatAppearanceRow& Row)
			{
				if (Row.Kind == Kind)
				{
					Out.Add(&Row);
				}
			});
		}
		Out.Sort([](const FBharatAppearanceRow& A, const FBharatAppearanceRow& B) { return A.Index < B.Index; });
		return Out;
	}

	FAppearanceLimits BuildAppearanceLimits(const UBharatContentSubsystem* Content)
	{
		FAppearanceLimits Limits;
		const UDataTable* Options = Table(Content, BharatCharacterTables::Appearance);
		if (!Options)
		{
			return Limits;
		}
		Limits.FacePresets = GetAppearanceOptions(Content, TEXT("face_preset")).Num();
		Limits.SkinTones = GetAppearanceOptions(Content, TEXT("skin_tone")).Num();
		Limits.BodyTypes = GetAppearanceOptions(Content, TEXT("body_type")).Num();
		auto Param = [Options](const TCHAR* Id) { return Options->FindRow<FBharatAppearanceRow>(Id, TEXT("BuildAppearanceLimits"), false); };
		if (const FBharatAppearanceRow* Height = Param(TEXT("param_height_cm")))
		{
			Limits.HeightMinCm = Height->Min;
			Limits.HeightMaxCm = Height->Max;
		}
		if (const FBharatAppearanceRow* Weight = Param(TEXT("param_weight_kg")))
		{
			Limits.WeightMinKg = Weight->Min;
			Limits.WeightMaxKg = Weight->Max;
		}
		if (const FBharatAppearanceRow* Bmi = Param(TEXT("param_bmi")))
		{
			Limits.BmiMin = Bmi->Min;
			Limits.BmiMax = Bmi->Max;
		}
		if (const FBharatAppearanceRow* Slider = Param(TEXT("param_face_slider")))
		{
			Limits.SliderMin = Slider->Min;
			Limits.SliderMax = Slider->Max;
		}
		if (const FBharatAppearanceRow* Tattoos = Param(TEXT("param_tattoos")))
		{
			Limits.MaxTattoos = FMath::RoundToInt(Tattoos->Max);
		}
		return Limits;
	}

	FAppearanceCatalog BuildAppearanceCatalog(const UBharatContentSubsystem* Content)
	{
		FAppearanceCatalog Catalog;
		auto Ids = [Content](const TCHAR* Kind, std::set<std::string>& Target)
		{
			for (const FBharatAppearanceRow* Row : GetAppearanceOptions(Content, Kind))
			{
				Target.insert(TCHAR_TO_UTF8(*Row->Id));
			}
		};
		Ids(TEXT("hair"), Catalog.Hair);
		Ids(TEXT("hair_colour"), Catalog.HairColours);
		Ids(TEXT("facial_hair"), Catalog.FacialHair);
		Ids(TEXT("tattoo"), Catalog.Tattoos);
		for (const FBharatAppearanceRow* Row : GetAppearanceOptions(Content, TEXT("clothing")))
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

	injury::EBodyPart ToRules(EBharatBodyPart Part)
	{
		return static_cast<injury::EBodyPart>(static_cast<int32>(Part));
	}

	EBharatBodyPart FromRules(injury::EBodyPart Part)
	{
		return static_cast<EBharatBodyPart>(FMath::Clamp(static_cast<int32>(Part), 0, injury::BodyPartCount - 1));
	}

	EBharatBleedSeverity FromRules(injury::EBleedSeverity Severity)
	{
		return static_cast<EBharatBleedSeverity>(static_cast<int32>(Severity));
	}

	injury::EBleedSeverity ToRules(EBharatBleedSeverity Severity)
	{
		return static_cast<injury::EBleedSeverity>(static_cast<int32>(Severity));
	}

	injury::EDamageKind ToRules(EBharatDamageKind Kind)
	{
		return static_cast<injury::EDamageKind>(static_cast<int32>(Kind));
	}
}
