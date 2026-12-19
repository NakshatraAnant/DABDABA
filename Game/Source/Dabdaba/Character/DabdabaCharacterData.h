// Copyright DABDABA. All rights reserved.
//
// Turns the Character content tables into the engine-free rules configs (DabdabaRules). Each builder starts from the
// rules defaults (which mirror the JSON) and overwrites them with the loaded rows, logging once if a table is missing,
// so a broken data build shows up in the log instead of silently changing gameplay.

#pragma once

#include "Character/DabdabaCharacterTypes.h"
#include "CoreMinimal.h"
#include "Rules/AppearanceRules.h"
#include "Rules/InjuryRules.h"
#include "Rules/NeedsRules.h"
#include "Rules/ProgressionRules.h"

class UDabdabaContentSubsystem;

namespace DabdabaCharacterData
{
	DABDABA_API UDabdabaContentSubsystem* GetContent(const UObject* WorldContext);

	DABDABA_API dabdaba::rules::FNeedsConfig BuildNeedsConfig(const UDabdabaContentSubsystem* Content);

	/** Temperature (deg C) at or above which thirst drains with its heat multiplier (needs.json heat_threshold_c). */
	DABDABA_API float GetHeatThresholdC(const UDabdabaContentSubsystem* Content);

	DABDABA_API dabdaba::rules::injury::FInjuryTuning BuildInjuryTuning(const UDabdabaContentSubsystem* Content);
	DABDABA_API std::vector<dabdaba::rules::injury::FCrashBand> BuildCrashBands(const UDabdabaContentSubsystem* Content);
	DABDABA_API dabdaba::rules::injury::FTreatmentItems BuildTreatmentItems(const UDabdabaContentSubsystem* Content);

	/** A numeric row of injuries.json settings, or Default. */
	DABDABA_API float GetInjurySetting(const UDabdabaContentSubsystem* Content, FName Id, float Default);
	/** A text row of injuries.json settings, or Default. */
	DABDABA_API FString GetInjurySettingText(const UDabdabaContentSubsystem* Content, FName Id, const FString& Default);

	/** The injuries.json row for a condition ("fracture_leg", "head_injury", ...), or null. */
	DABDABA_API const FDabdabaInjuryRow* FindInjuryRow(const UDabdabaContentSubsystem* Content, FName Id);

	/** economy.json numbers for progression, death and characters (defaults if the table is not built yet). */
	DABDABA_API const FDabdabaCharacterEconomyRow& GetEconomy(const UDabdabaContentSubsystem* Content);
	DABDABA_API dabdaba::rules::FXpCurve BuildXpCurve(const UDabdabaContentSubsystem* Content);
	DABDABA_API dabdaba::rules::FSkillConfig BuildSkillConfig(const UDabdabaContentSubsystem* Content);
	DABDABA_API dabdaba::rules::FReputationConfig BuildReputationConfig(const UDabdabaContentSubsystem* Content);

	/** Appearance limits from the parameter rows and option counts; catalog of valid ids per list. */
	DABDABA_API dabdaba::rules::FAppearanceLimits BuildAppearanceLimits(const UDabdabaContentSubsystem* Content);
	DABDABA_API dabdaba::rules::FAppearanceCatalog BuildAppearanceCatalog(const UDabdabaContentSubsystem* Content);

	/** All appearance rows of one kind, sorted by Index. */
	DABDABA_API TArray<const FDabdabaAppearanceRow*> GetAppearanceOptions(const UDabdabaContentSubsystem* Content, const FString& Kind);

	/** Parses "Name=0.4" into a morph name and weight; "Name=low"/"Name=high" give -1 / +1. */
	DABDABA_API bool ParseMorph(const FString& Entry, FName& OutName, float& OutWeight);

	DABDABA_API dabdaba::rules::injury::EBodyPart ToRules(EDabdabaBodyPart Part);
	DABDABA_API EDabdabaBodyPart FromRules(dabdaba::rules::injury::EBodyPart Part);
	DABDABA_API EDabdabaBleedSeverity FromRules(dabdaba::rules::injury::EBleedSeverity Severity);
	DABDABA_API dabdaba::rules::injury::EBleedSeverity ToRules(EDabdabaBleedSeverity Severity);
	DABDABA_API dabdaba::rules::injury::EDamageKind ToRules(EDabdabaDamageKind Kind);
}
