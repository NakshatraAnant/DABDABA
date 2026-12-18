// Copyright [Working title]. All rights reserved.

#include "Combat/BharatCombatTypes.h"

#include "Core/BharatContentSubsystem.h"
#include "Law/BharatGameplayHelpers.h"

DEFINE_LOG_CATEGORY(LogBharatCombat);

BHARAT_REGISTER_CONTENT_TABLE("Firearms", FBharatFirearmRow, "Firearms.json");
BHARAT_REGISTER_CONTENT_TABLE("Melee", FBharatMeleeRow, "Melee.json");
BHARAT_REGISTER_CONTENT_TABLE("CombatRules", FBharatCombatRulesRow, "CombatRules.json");

namespace BharatCombat
{
	const FBharatCombatRulesRow& GetCombatRules(const UObject* WorldContext)
	{
		static const FBharatCombatRulesRow Fallback;
		if (const UBharatContentSubsystem* Content = BharatGameplay::GetContent(WorldContext))
		{
			if (const UDataTable* Table = Content->GetTable(BharatCombatTables::CombatRules))
			{
				if (const FBharatCombatRulesRow* Row = Table->FindRow<FBharatCombatRulesRow>(BharatCombatTables::RowDefault, TEXT("GetCombatRules"), false))
				{
					return *Row;
				}
			}
		}
		return Fallback;
	}

	const FBharatFirearmRow* FindFirearm(const UObject* WorldContext, FName WeaponId)
	{
		const UBharatContentSubsystem* Content = BharatGameplay::GetContent(WorldContext);
		const UDataTable* Table = Content ? Content->GetTable(BharatCombatTables::Firearms) : nullptr;
		return Table && !WeaponId.IsNone() ? Table->FindRow<FBharatFirearmRow>(WeaponId, TEXT("FindFirearm"), false) : nullptr;
	}

	const FBharatMeleeRow* FindMelee(const UObject* WorldContext, FName WeaponId)
	{
		const UBharatContentSubsystem* Content = BharatGameplay::GetContent(WorldContext);
		const UDataTable* Table = Content ? Content->GetTable(BharatCombatTables::Melee) : nullptr;
		return Table && !WeaponId.IsNone() ? Table->FindRow<FBharatMeleeRow>(WeaponId, TEXT("FindMelee"), false) : nullptr;
	}

	bharat::rules::FFirearmStats ToStats(const FBharatFirearmRow& Row)
	{
		bharat::rules::FFirearmStats Stats;
		if (!bharat::rules::ParseWeaponClass(TCHAR_TO_UTF8(*Row.Class), Stats.Class))
		{
			UE_LOG(LogBharatCombat, Warning, TEXT("Firearm %s has unknown class '%s'; treated as handgun"), *Row.Id, *Row.Class);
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
		bool ParseRegion(const FString& Text, bharat::rules::EBodyRegion& Out)
		{
			using bharat::rules::EBodyRegion;
			if (Text == TEXT("head")) { Out = EBodyRegion::Head; return true; }
			if (Text == TEXT("torso")) { Out = EBodyRegion::Torso; return true; }
			if (Text == TEXT("arm")) { Out = EBodyRegion::Arm; return true; }
			if (Text == TEXT("leg")) { Out = EBodyRegion::Leg; return true; }
			return false;
		}
	}

	bharat::rules::FArmourRules ToArmourRules(const FBharatCombatRulesRow& Rules)
	{
		bharat::rules::FArmourRules Out;
		Out.CoveredRegionsMask = 0;
		for (const FString& Region : Rules.ArmourCovers)
		{
			bharat::rules::EBodyRegion Parsed;
			if (ParseRegion(Region, Parsed))
			{
				Out.CoveredRegionsMask |= bharat::rules::RegionBit(Parsed);
			}
		}
		Out.StoppedClassesMask = 0;
		for (const FString& Class : Rules.ArmourStopsClasses)
		{
			bharat::rules::EWeaponClass Parsed;
			if (bharat::rules::ParseWeaponClass(TCHAR_TO_UTF8(*Class), Parsed))
			{
				Out.StoppedClassesMask |= bharat::rules::ClassBit(Parsed);
			}
		}
		Out.StoppedBluntPercent = Rules.ArmourHandgunBluntDamagePercent;
		Out.UnstoppedReductionPercent = Rules.ArmourRifleDamageReductionPercent;
		Out.MaxDurability = Rules.ArmourDurability;
		Out.DurabilityLossPerHit = {{Rules.ArmourDurabilityLossPerHitHandgun, Rules.ArmourDurabilityLossPerHitShotgun,
			Rules.ArmourDurabilityLossPerHitSmg, Rules.ArmourDurabilityLossPerHitRifle}};
		return Out;
	}

	bharat::rules::FBodyMultipliers ToMultipliers(const FBharatCombatRulesRow& Rules)
	{
		bharat::rules::FBodyMultipliers Out;
		Out.Head = Rules.BodyPartMultipliersHead;
		Out.Torso = Rules.BodyPartMultipliersTorso;
		Out.Arm = Rules.BodyPartMultipliersArm;
		Out.Leg = Rules.BodyPartMultipliersLeg;
		return Out;
	}

	double MaterialMm(const FBharatCombatRulesRow& Rules, const FString& MaterialId)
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

	bharat::rules::FVec3 ToVec(const FVector& V)
	{
		return {V.X, V.Y, V.Z};
	}

	FVector FromVec(const bharat::rules::FVec3& V)
	{
		return FVector(V.X, V.Y, V.Z);
	}

	EBharatBodyPart ToBodyPart(bharat::rules::EBodyRegion Region, bool bLeft)
	{
		switch (Region)
		{
		case bharat::rules::EBodyRegion::Head: return EBharatBodyPart::Head;
		case bharat::rules::EBodyRegion::Arm: return bLeft ? EBharatBodyPart::LeftArm : EBharatBodyPart::RightArm;
		case bharat::rules::EBodyRegion::Leg: return bLeft ? EBharatBodyPart::LeftLeg : EBharatBodyPart::RightLeg;
		default: return EBharatBodyPart::Torso;
		}
	}
}
