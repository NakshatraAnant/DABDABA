// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/DabdabaTypes.h"
#include "Engine/DataTable.h"
#include "Rules/CombatRules.h"

#include "DabdabaCombatTypes.generated.h"

DABDABA_API DECLARE_LOG_CATEGORY_EXTERN(LogDabdabaCombat, Log, All);

namespace DabdabaCombatTables
{
	inline const FName Firearms(TEXT("Firearms"));
	inline const FName Melee(TEXT("Melee"));
	/** Single-row table from the root of weapons.json (Shared-file request in docs/manual/WS-F.md). */
	inline const FName CombatRules(TEXT("CombatRules"));
	inline const FName RowDefault(TEXT("default"));
}

/** weapons.json "firearms". Fictional designs only. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaFirearmRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") FString Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") FString DisplayName;
	/** handgun, shotgun, smg or rifle. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") FString Class;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") FString Calibre;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float Damage = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") int32 Magazine = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float ReloadS = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float Rpm = 60.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float MuzzleVelocityMps = 300.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float BulletMassG = 8.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float EffectiveRangeM = 50.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float MaxRangeM = 100.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float FalloffStartM = 25.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float FalloffMinPercent = 60.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float RecoilVerticalDeg = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float RecoilHorizontalDeg = 0.5f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float RecoilRecoveryDegPerS = 8.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float SpreadHipDeg = 2.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float SpreadAdsDeg = 0.5f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float PenetrationMmSteel = 2.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") bool bCivilianLicensable = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") bool bPoliceIssue = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") int32 Price = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") FString AmmoItem;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") int32 AmmoPricePerRound = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") int32 Pellets = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") bool bReloadPerRound = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") int32 MinPoliceRank = 0;
};

/** weapons.json "melee". */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaMeleeRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") FString Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") FString DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float Damage = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float RangeCm = 150.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float CooldownS = 0.6f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float StaminaCost = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float FractureChancePercent = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float BleedChancePercent = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") bool bPoliceIssue = false;
};

/**
 * Root-level numbers of weapons.json as one row named "default". Defaults equal the source file so combat follows the
 * design until the single-row table is generated.
 */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaCombatRulesRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float HealthMax = 100.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float BodyPartMultipliersHead = 3.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float BodyPartMultipliersTorso = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float BodyPartMultipliersArm = 0.6f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float BodyPartMultipliersLeg = 0.7f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") FString ArmourItem = TEXT("gear_armour_vest");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") TArray<FString> ArmourCovers = {TEXT("torso")};
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") TArray<FString> ArmourStopsClasses = {TEXT("handgun")};
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float ArmourHandgunBluntDamagePercent = 15.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float ArmourRifleDamageReductionPercent = 50.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float ArmourDurability = 100.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float ArmourDurabilityLossPerHitHandgun = 12.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float ArmourDurabilityLossPerHitShotgun = 18.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float ArmourDurabilityLossPerHitSmg = 10.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float ArmourDurabilityLossPerHitRifle = 25.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float MaterialsPenetrationMmSteelEquivalentCarDoor = 2.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float MaterialsPenetrationMmSteelEquivalentCarGlass = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float MaterialsPenetrationMmSteelEquivalentCarEngineBlock = 60.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float MaterialsPenetrationMmSteelEquivalentWoodDoor = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float MaterialsPenetrationMmSteelEquivalentBrickWall = 40.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float MaterialsPenetrationMmSteelEquivalentConcreteWall = 80.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat") float MaterialsPenetrationMmSteelEquivalentSteelShutter = 3.f;
};

namespace DabdabaCombat
{
	DABDABA_API const FDabdabaCombatRulesRow& GetCombatRules(const UObject* WorldContext);
	DABDABA_API const FDabdabaFirearmRow* FindFirearm(const UObject* WorldContext, FName WeaponId);
	DABDABA_API const FDabdabaMeleeRow* FindMelee(const UObject* WorldContext, FName WeaponId);

	DABDABA_API dabdaba::rules::FFirearmStats ToStats(const FDabdabaFirearmRow& Row);
	DABDABA_API dabdaba::rules::FArmourRules ToArmourRules(const FDabdabaCombatRulesRow& Rules);
	DABDABA_API dabdaba::rules::FBodyMultipliers ToMultipliers(const FDabdabaCombatRulesRow& Rules);

	/** Steel-equivalent mm of a material id ("car_door", "brick_wall"...); negative when unknown (treated as solid). */
	DABDABA_API double MaterialMm(const FDabdabaCombatRulesRow& Rules, const FString& MaterialId);

	DABDABA_API dabdaba::rules::FVec3 ToVec(const FVector& V);
	DABDABA_API FVector FromVec(const dabdaba::rules::FVec3& V);

	/** Body part from a region and side, for ADabdabaCharacter::ApplyBodyDamage. */
	DABDABA_API EDabdabaBodyPart ToBodyPart(dabdaba::rules::EBodyRegion Region, bool bLeft);
}
