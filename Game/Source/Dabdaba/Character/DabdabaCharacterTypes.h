// Copyright DABDABA. All rights reserved.
//
// Types of the Character system (body, needs, injuries, progression, appearance) and its content rows. Row structs
// declare exactly the generated columns they read (docs/dev/CONTRACTS.md section 2).

#pragma once

#include "Core/DabdabaTypes.h"
#include "CoreMinimal.h"
#include "Engine/DataTable.h"

#include "DabdabaCharacterTypes.generated.h"

DABDABA_API DECLARE_LOG_CATEGORY_EXTERN(LogDabdabaCharacter, Log, All);

/** Content table ids owned by the Character system. */
namespace DabdabaCharacterTables
{
	inline const FName Needs(TEXT("Needs"));
	inline const FName Injuries(TEXT("Injuries"));
	inline const FName CrashBands(TEXT("CrashBands"));
	inline const FName InjurySettings(TEXT("InjurySettings"));
	inline const FName Appearance(TEXT("Appearance"));
	/** Same generated file as Economy's "EconomyRules" (single row "default"), read with the columns this system needs. */
	inline const FName CharacterEconomy(TEXT("CharacterEconomy"));
}

UENUM(BlueprintType)
enum class EDabdabaNeed : uint8
{
	Hunger,
	Thirst,
	Energy,
	Hygiene
};

UENUM(BlueprintType)
enum class EDabdabaGait : uint8
{
	Walk,
	Jog,
	Sprint
};

UENUM(BlueprintType)
enum class EDabdabaSkill : uint8
{
	Driving,
	Shooting,
	Fitness,
	Mechanics,
	Charisma,
	Business
};

UENUM(BlueprintType)
enum class EDabdabaReputationAxis : uint8
{
	Civic,
	Street
};

UENUM(BlueprintType)
enum class EDabdabaBleedSeverity : uint8
{
	None,
	Minor,
	Severe
};

/** Clothing slots (docs/04_Art_and_UI.md), same order as dabdaba::rules::EClothingSlot. */
UENUM(BlueprintType)
enum class EDabdabaClothingSlot : uint8
{
	Top,
	Bottom,
	Footwear,
	Outerwear,
	Head,
	Face,
	Wrist,
	Bag
};

/** State of one body part. Replicated to everyone: a limp or a bloody arm is visible to other players. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaBodyPartState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Injury")
	EDabdabaBodyPart Part = EDabdabaBodyPart::Torso;

	UPROPERTY(BlueprintReadOnly, Category = "Injury")
	EDabdabaBleedSeverity Bleeding = EDabdabaBleedSeverity::None;

	UPROPERTY(BlueprintReadOnly, Category = "Injury")
	bool bFractured = false;

	/** Head only: blurred vision until treated at the hospital. */
	UPROPERTY(BlueprintReadOnly, Category = "Injury")
	bool bHeadInjury = false;

	/** A first-aid kit closed the wound (no more bleeding); it still heals properly only at the hospital. */
	UPROPERTY(BlueprintReadOnly, Category = "Injury")
	bool bBandaged = false;

	bool IsHurt() const { return Bleeding != EDabdabaBleedSeverity::None || bFractured || bHeadInjury || bBandaged; }
};

/** Combined effect of the needs on the body (for HUD blur, movement and NPC reactions). */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaNeedsEffects
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Needs") float StaminaMaxMultiplier = 1.f;
	UPROPERTY(BlueprintReadOnly, Category = "Needs") float StaminaRegenMultiplier = 1.f;
	UPROPERTY(BlueprintReadOnly, Category = "Needs") float EdgeBlur = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Needs") float ReactionDelaySeconds = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Needs") float DrivingBlur = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Needs") bool bNpcReacts = false;
	UPROPERTY(BlueprintReadOnly, Category = "Needs") bool bJobRefusal = false;
	UPROPERTY(BlueprintReadOnly, Category = "Needs") float HealthLossPerSecond = 0.f;
};

/** needs.json -> needs. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaNeedRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Needs") FString Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Needs") FString DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Needs") FString FixedBy;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Needs") float DrainRealSeconds = 7200.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Needs") float HeatDrainMultiplier = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Needs") float HeatThresholdC = 32.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Needs") float ExertionDrainMultiplier = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Needs") float SleepDrainMultiplier = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Needs") float SleepRestoreRealSeconds = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Needs") float LowThreshold = 30.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Needs") float CriticalThreshold = 10.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Needs") float LowStaminaMaxMultiplier = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Needs") float LowStaminaRegenMultiplier = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Needs") float LowEdgeBlur = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Needs") float LowReactionDelayS = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Needs") float LowDrivingBlur = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Needs") bool bLowNpcReacts = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Needs") bool bLowJobRefusal = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Needs") float CriticalStaminaMaxMultiplier = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Needs") float CriticalStaminaRegenMultiplier = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Needs") float CriticalEdgeBlur = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Needs") float CriticalReactionDelayS = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Needs") float CriticalDrivingBlur = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Needs") bool bCriticalNpcReacts = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Needs") bool bCriticalJobRefusal = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Needs") float HealthLossPerMinuteAtZero = 0.f;
};

/** injuries.json -> injuries. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaInjuryRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Injury") FString Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Injury") FString DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Injury") FString Kind;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Injury") float HealthPerSecond = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Injury") FString TreatmentItem;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Injury") bool bFirstAidStops = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Injury") float SpeedMultiplier = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Injury") bool bBlocksSprint = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Injury") bool bBlocksTwoWheeler = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Injury") bool bBlocksAim = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Injury") float VisionBlur = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Injury") FString HudText;
};

/** injuries.json -> crash_bands. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaCrashBandRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Injury") FString Exposure;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Injury") float MinSpeedKmh = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Injury") float HeadDamage = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Injury") float TorsoDamage = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Injury") float LimbDamage = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Injury") int32 LimbHits = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Injury") float BleedChance = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Injury") float FractureChance = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Injury") float HeadInjuryChance = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Injury") float HelmetHeadDamageMultiplier = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Injury") float HelmetHeadInjuryMultiplier = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Injury") float SeatbeltDamageMultiplier = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Injury") float SeatbeltHeadInjuryMultiplier = 1.f;
};

/** injuries.json -> settings: one named number or text per row. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaInjurySettingRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Injury") float Value = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Injury") FString Text;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Injury") FString Note;
};

/** appearance.json -> options. One row per creator option, slot, clothing item or slider parameter. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaAppearanceRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Appearance") FString Id;
	/** face_preset, skin_tone, body_type, hair, hair_colour, facial_hair, tattoo, mark_shape, mark_site, voice, clothing_slot, clothing, parameter. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Appearance") FString Kind;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Appearance") int32 Index = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Appearance") FString DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Appearance") FString Hex;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Appearance") FString MaterialParam;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Appearance") FString Slot;
	/** Soft object path of the mesh or MetaHuman preset; empty means the base mesh. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Appearance") FString Asset;
	/** "MorphName=weight" (options) or "MorphName=low|high" (parameters). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Appearance") TArray<FString> Morphs;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Appearance") float Min = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Appearance") float Max = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Appearance") float DefaultValue = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Appearance") bool bIsHelmet = false;
	/** Every new character owns this item without buying it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Appearance") bool bStarter = false;
	/** Mark sites: the centre on the skin texture and the width as a fraction of it. Slot says which texture. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Appearance") float MarkU = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Appearance") float MarkV = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Appearance") float MarkSize = 0.f;
};

/** economy.json root (generated as one row "default"): the columns Character reads. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaCharacterEconomyRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Progression") int32 ProgressionMaxLevel = 100;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Progression") FString ProgressionXpCurve;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Progression") TArray<FString> ProgressionSkills;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Progression") float ProgressionSkillMax = 100.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Progression") float ProgressionSkillPerkCapPercent = 10.f;
	/** Requested addition to economy.json (WS-D report); 0 means "use the rules default". */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Progression") float ProgressionSkillGainPerXp = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Progression") int32 ProgressionReputationMin = -100;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Progression") int32 ProgressionReputationMax = 100;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Progression") int32 NewPlayerProtectionPlaytimeMinutes = 180;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Progression") FString NewPlayerProtectionTag;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Death") int32 DeathDownedWindowSeconds = 300;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Death") bool bDeathPermanentDeathRequiresPlayerChoice = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Characters") int32 CharactersNameMinLength = 3;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Characters") int32 CharactersNameMaxLength = 24;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Characters") int32 CharactersMaxPerAccount = 3;
};
