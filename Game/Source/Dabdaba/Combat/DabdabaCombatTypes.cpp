// Copyright DABDABA. All rights reserved.

#include "Combat/DabdabaCombatTypes.h"

#include "Core/DabdabaContentSubsystem.h"
#include "Law/DabdabaGameplayHelpers.h"

DEFINE_LOG_CATEGORY(LogDabdabaCombat);

DABDABA_REGISTER_CONTENT_TABLE("Firearms", FDabdabaFirearmRow, "Firearms.json");
DABDABA_REGISTER_CONTENT_TABLE("Melee", FDabdabaMeleeRow, "Melee.json");
DABDABA_REGISTER_CONTENT_TABLE("CombatRules", FDabdabaCombatRulesRow, "CombatRules.json");

namespace DabdabaCombat
{
	const FDabdabaCombatRulesRow& GetCombatRules(const UObject* WorldContext)
	{
		static const FDabdabaCombatRulesRow Fallback;
		if (const UDabdabaContentSubsystem* Content = DabdabaGameplay::GetContent(WorldContext))
		{
			if (const UDataTable* Table = Content->GetTable(DabdabaCombatTables::CombatRules))
			{
				if (const FDabdabaCombatRulesRow* Row = Table->FindRow<FDabdabaCombatRulesRow>(DabdabaCombatTables::RowDefault, TEXT("GetCombatRules"), false))
				{
					return *Row;
				}
			}
		}
		return Fallback;
	}

	const FDabdabaFirearmRow* FindFirearm(const UObject* WorldContext, FName WeaponId)
	{
		const UDabdabaContentSubsystem* Content = DabdabaGameplay::GetContent(WorldContext);
		const UDataTable* Table = Content ? Content->GetTable(DabdabaCombatTables::Firearms) : nullptr;
		return Table && !WeaponId.IsNone() ? Table->FindRow<FDabdabaFirearmRow>(WeaponId, TEXT("FindFirearm"), false) : nullptr;
	}

	const FDabdabaMeleeRow* FindMelee(const UObject* WorldContext, FName WeaponId)
	{
		const UDabdabaContentSubsystem* Content = DabdabaGameplay::GetContent(WorldContext);
		const UDataTable* Table = Content ? Content->GetTable(DabdabaCombatTables::Melee) : nullptr;
		return Table && !WeaponId.IsNone() ? Table->FindRow<FDabdabaMeleeRow>(WeaponId, TEXT("FindMelee"), false) : nullptr;
	}

	dabdaba::rules::FFirearmStats ToStats(const FDabdabaFirearmRow& Row)
	{
		dabdaba::rules::FFirearmStats Stats;
		if (!dabdaba::rules::ParseWeaponClass(TCHAR_TO_UTF8(*Row.Class), Stats.Class))
		{
			UE_LOG(LogDabdabaCombat, Warning, TEXT("Firearm %s has unknown class '%s'; treated as handgun"), *Row.Id, *Row.Class);
		}
		Stats.Damage = Row.Damage;
		Stats.Pellets = FMath::Max(1, Row.Pellets);
		Stats.Magazine = FMath::Max(1, Row.Magazine);
		Stats.ReloadS = Row.ReloadS;
		Stats.bReloadPerRound = Row.bReloadPerRound;
		Stats.Rpm = Row.Rpm;
		Stats.MuzzleVelocityMps = Row.MuzzleVelocityMps;
		Stats.EffectiveRangeM = Row.EffectiveRangeM;
		Stats.MaxRangeM = Row.MaxRangeM;
		Stats.FalloffStartM = Row.FalloffStartM;
		Stats.FalloffMinPercent = Row.FalloffMinPercent;
		Stats.RecoilVerticalDeg = Row.RecoilVerticalDeg;
		Stats.RecoilHorizontalDeg = Row.RecoilHorizontalDeg;
		Stats.RecoilRecoveryDegPerS = Row.RecoilRecoveryDegPerS;
		Stats.SpreadHipDeg = Row.SpreadHipDeg;
		Stats.SpreadAdsDeg = Row.SpreadAdsDeg;
		Stats.PenetrationMmSteel = Row.PenetrationMmSteel;
		return Stats;
	}

	namespace
	{
		bool ParseRegion(const FString& Text, dabdaba::rules::EBodyRegion& Out)
		{
			using dabdaba::rules::EBodyRegion;
			if (Text == TEXT("head")) { Out = EBodyRegion::Head; return true; }
			if (Text == TEXT("torso")) { Out = EBodyRegion::Torso; return true; }
			if (Text == TEXT("arm")) { Out = EBodyRegion::Arm; return true; }
			if (Text == TEXT("leg")) { Out = EBodyRegion::Leg; return true; }
			return false;
		}
	}

	dabdaba::rules::FArmourRules ToArmourRules(const FDabdabaCombatRulesRow& Rules)
	{
		dabdaba::rules::FArmourRules Out;
		Out.CoveredRegionsMask = 0;
		for (const FString& Region : Rules.ArmourCovers)
		{
			dabdaba::rules::EBodyRegion Parsed;
			if (ParseRegion(Region, Parsed))
			{
				Out.CoveredRegionsMask |= dabdaba::rules::RegionBit(Parsed);
			}
		}
		Out.StoppedClassesMask = 0;
		for (const FString& Class : Rules.ArmourStopsClasses)
		{
			dabdaba::rules::EWeaponClass Parsed;
			if (dabdaba::rules::ParseWeaponClass(TCHAR_TO_UTF8(*Class), Parsed))
			{
				Out.StoppedClassesMask |= dabdaba::rules::ClassBit(Parsed);
			}
		}
		Out.StoppedBluntPercent = Rules.ArmourHandgunBluntDamagePercent;
		Out.UnstoppedReductionPercent = Rules.ArmourRifleDamageReductionPercent;
		Out.MaxDurability = Rules.ArmourDurability;
		Out.DurabilityLossPerHit = {{Rules.ArmourDurabilityLossPerHitHandgun, Rules.ArmourDurabilityLossPerHitShotgun,
			Rules.ArmourDurabilityLossPerHitSmg, Rules.ArmourDurabilityLossPerHitRifle}};
		return Out;
	}

	dabdaba::rules::FBodyMultipliers ToMultipliers(const FDabdabaCombatRulesRow& Rules)
	{
		dabdaba::rules::FBodyMultipliers Out;
		Out.Head = Rules.BodyPartMultipliersHead;
		Out.Torso = Rules.BodyPartMultipliersTorso;
		Out.Arm = Rules.BodyPartMultipliersArm;
		Out.Leg = Rules.BodyPartMultipliersLeg;
		return Out;
	}

	double MaterialMm(const FDabdabaCombatRulesRow& Rules, const FString& MaterialId)
	{
		const FString Id = MaterialId.ToLower();
		if (Id == TEXT("car_door")) return Rules.MaterialsPenetrationMmSteelEquivalentCarDoor;
		if (Id == TEXT("car_glass")) return Rules.MaterialsPenetrationMmSteelEquivalentCarGlass;
		if (Id == TEXT("car_engine_block")) return Rules.MaterialsPenetrationMmSteelEquivalentCarEngineBlock;
		if (Id == TEXT("wood_door")) return Rules.MaterialsPenetrationMmSteelEquivalentWoodDoor;
		if (Id == TEXT("brick_wall")) return Rules.MaterialsPenetrationMmSteelEquivalentBrickWall;
		if (Id == TEXT("concrete_wall")) return Rules.MaterialsPenetrationMmSteelEquivalentConcreteWall;
		if (Id == TEXT("steel_shutter")) return Rules.MaterialsPenetrationMmSteelEquivalentSteelShutter;
		return -1.0;
	}

	dabdaba::rules::FVec3 ToVec(const FVector& V)
	{
		return {V.X, V.Y, V.Z};
	}

	FVector FromVec(const dabdaba::rules::FVec3& V)
	{
		return FVector(V.X, V.Y, V.Z);
	}

	EDabdabaBodyPart ToBodyPart(dabdaba::rules::EBodyRegion Region, bool bLeft)
	{
		switch (Region)
		{
		case dabdaba::rules::EBodyRegion::Head: return EDabdabaBodyPart::Head;
		case dabdaba::rules::EBodyRegion::Arm: return bLeft ? EDabdabaBodyPart::LeftArm : EDabdabaBodyPart::RightArm;
		case dabdaba::rules::EBodyRegion::Leg: return bLeft ? EDabdabaBodyPart::LeftLeg : EDabdabaBodyPart::RightLeg;
		default: return EDabdabaBodyPart::Torso;
		}
	}
}
