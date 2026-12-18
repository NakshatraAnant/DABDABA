// Copyright [Working title]. All rights reserved.
//
// Turns the Character content tables into the engine-free rules configs (BharatRules). Each builder starts from the
// rules defaults (which mirror the JSON) and overwrites them with the loaded rows, logging once if a table is missing,
// so a broken data build shows up in the log instead of silently changing gameplay.

#pragma once

#include "Character/BharatCharacterTypes.h"
#include "CoreMinimal.h"
#include "Rules/AppearanceRules.h"
#include "Rules/InjuryRules.h"
#include "Rules/NeedsRules.h"
#include "Rules/ProgressionRules.h"

class UBharatContentSubsystem;

namespace BharatCharacterData
{
	BHARAT_API UBharatContentSubsystem* GetContent(const UObject* WorldContext);

	BHARAT_API bharat::rules::FNeedsConfig BuildNeedsConfig(const UBharatContentSubsystem* Content);

	/** Temperature (deg C) at or above which thirst drains with its heat multiplier (needs.json heat_threshold_c). */
	BHARAT_API float GetHeatThresholdC(const UBharatContentSubsystem* Content);

	BHARAT_API bharat::rules::injury::FInjuryTuning BuildInjuryTuning(const UBharatContentSubsystem* Content);
	BHARAT_API std::vector<bharat::rules::injury::FCrashBand> BuildCrashBands(const UBharatContentSubsystem* Content);
	BHARAT_API bharat::rules::injury::FTreatmentItems BuildTreatmentItems(const UBharatContentSubsystem* Content);

	/** A numeric row of injuries.json settings, or Default. */
	BHARAT_API float GetInjurySetting(const UBharatContentSubsystem* Content, FName Id, float Default);
	/** A text row of injuries.json settings, or Default. */
	BHARAT_API FString GetInjurySettingText(const UBharatContentSubsystem* Content, FName Id, const FString& Default);

	/** The injuries.json row for a condition ("fracture_leg", "head_injury", ...), or null. */
	BHARAT_API const FBharatInjuryRow* FindInjuryRow(const UBharatContentSubsystem* Content, FName Id);

	/** economy.json numbers for progression, death and characters (defaults if the table is not built yet). */
	BHARAT_API const FBharatCharacterEconomyRow& GetEconomy(const UBharatContentSubsystem* Content);
	BHARAT_API bharat::rules::FXpCurve BuildXpCurve(const UBharatContentSubsystem* Content);
	BHARAT_API bharat::rules::FSkillConfig BuildSkillConfig(const UBharatContentSubsystem* Content);
	BHARAT_API bharat::rules::FReputationConfig BuildReputationConfig(const UBharatContentSubsystem* Content);

	/** Appearance limits from the parameter rows and option counts; catalog of valid ids per list. */
	BHARAT_API bharat::rules::FAppearanceLimits BuildAppearanceLimits(const UBharatContentSubsystem* Content);
	BHARAT_API bharat::rules::FAppearanceCatalog BuildAppearanceCatalog(const UBharatContentSubsystem* Content);

	/** All appearance rows of one kind, sorted by Index. */
	BHARAT_API TArray<const FBharatAppearanceRow*> GetAppearanceOptions(const UBharatContentSubsystem* Content, const FString& Kind);

	/** Parses "Name=0.4" into a morph name and weight; "Name=low"/"Name=high" give -1 / +1. */
	BHARAT_API bool ParseMorph(const FString& Entry, FName& OutName, float& OutWeight);

	BHARAT_API bharat::rules::injury::EBodyPart ToRules(EBharatBodyPart Part);
	BHARAT_API EBharatBodyPart FromRules(bharat::rules::injury::EBodyPart Part);
	BHARAT_API EBharatBleedSeverity FromRules(bharat::rules::injury::EBleedSeverity Severity);
	BHARAT_API bharat::rules::injury::EBleedSeverity ToRules(EBharatBleedSeverity Severity);
	BHARAT_API bharat::rules::injury::EDamageKind ToRules(EBharatDamageKind Kind);
}
