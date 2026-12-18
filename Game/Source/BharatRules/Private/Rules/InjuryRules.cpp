// Copyright [Working title]. All rights reserved.

#include "Rules/InjuryRules.h"

#include <cmath>

namespace bharat::rules::injury
{
	std::uint64_t FInjuryRandom::NextU64()
	{
		State += 0x9E3779B97F4A7C15ull;
		std::uint64_t Z = State;
		Z = (Z ^ (Z >> 30)) * 0xBF58476D1CE4E5B9ull;
		Z = (Z ^ (Z >> 27)) * 0x94D049BB133111EBull;
		return Z ^ (Z >> 31);
	}

	double FInjuryRandom::NextUnit()
	{
		// 53 random bits give every double in [0, 1) with equal spacing.
		return static_cast<double>(NextU64() >> 11) * (1.0 / 9007199254740992.0);
	}

	bool FInjuryRandom::Roll(double Chance)
	{
		if (Chance <= 0.0)
		{
			return false;
		}
		if (Chance >= 1.0)
		{
			return true;
		}
		return NextUnit() < Chance;
	}

	int FInjuryRandom::NextIndex(int Count)
	{
		if (Count <= 1)
		{
			return 0;
		}
		return static_cast<int>(NextU64() % static_cast<std::uint64_t>(Count));
	}

	FHitOutcome ResolveHit(const FHitInput& Hit, const FInjuryTuning& Tuning, FInjuryRandom& Random)
	{
		FHitOutcome Out;
		Out.Part = Hit.Part;
		Out.HealthLoss = Hit.Damage > 0.0 ? Hit.Damage : 0.0;
		if (Out.HealthLoss <= 0.0)
		{
			return Out;
		}

		// Rolls happen in a fixed order so the same seed always gives the same outcome.
		const bool bBleedRoll = Random.Roll(Hit.BleedChance);
		const double FractureChance = Hit.bStoppedByArmour ? Hit.FractureChance * Tuning.ArmourFractureMultiplier : Hit.FractureChance;
		const bool bFractureRoll = Random.Roll(FractureChance);

		if (bBleedRoll && !Hit.bStoppedByArmour)
		{
			Out.Bleed = Hit.Damage >= Tuning.SevereBleedDamage ? EBleedSeverity::Severe : EBleedSeverity::Minor;
		}
		Out.bFracture = bFractureRoll && IsLimb(Hit.Part);
		Out.bHeadInjury = Hit.Part == EBodyPart::Head && Hit.Damage >= Tuning.HeadInjuryDamage;
		return Out;
	}

	std::vector<FCrashBand> MakeDefaultCrashBands()
	{
		auto Open = [](double Speed, double Head, double Torso, double Limb, int Hits, double Bleed, double Fracture, double HeadInjury, double HelmetDamage, double HelmetInjury)
		{
			FCrashBand Band;
			Band.Exposure = ECrashExposure::Open;
			Band.MinSpeedKmh = Speed;
			Band.HeadDamage = Head;
			Band.TorsoDamage = Torso;
			Band.LimbDamage = Limb;
			Band.LimbHits = Hits;
			Band.BleedChance = Bleed;
			Band.FractureChance = Fracture;
			Band.HeadInjuryChance = HeadInjury;
			Band.HelmetHeadDamageMultiplier = HelmetDamage;
			Band.HelmetHeadInjuryMultiplier = HelmetInjury;
			return Band;
		};
		auto Enclosed = [](double Speed, double Head, double Torso, double Limb, int Hits, double Bleed, double Fracture, double HeadInjury, double BeltDamage, double BeltInjury)
		{
			FCrashBand Band;
			Band.Exposure = ECrashExposure::Enclosed;
			Band.MinSpeedKmh = Speed;
			Band.HeadDamage = Head;
			Band.TorsoDamage = Torso;
			Band.LimbDamage = Limb;
			Band.LimbHits = Hits;
			Band.BleedChance = Bleed;
			Band.FractureChance = Fracture;
			Band.HeadInjuryChance = HeadInjury;
			Band.SeatbeltDamageMultiplier = BeltDamage;
			Band.SeatbeltHeadInjuryMultiplier = BeltInjury;
			return Band;
		};
		return {
			Open(15.0, 8.0, 6.0, 10.0, 1, 0.4, 0.1, 0.25, 0.3, 0.1),
			Open(30.0, 20.0, 12.0, 18.0, 2, 0.6, 0.35, 0.6, 0.3, 0.1),
			Open(50.0, 45.0, 25.0, 28.0, 2, 0.8, 0.6, 0.9, 0.35, 0.15),
			Open(80.0, 90.0, 45.0, 40.0, 3, 0.95, 0.85, 1.0, 0.45, 0.3),
			Enclosed(25.0, 6.0, 8.0, 6.0, 1, 0.2, 0.05, 0.2, 0.4, 0.2),
			Enclosed(50.0, 25.0, 25.0, 15.0, 1, 0.5, 0.3, 0.7, 0.35, 0.2),
			Enclosed(80.0, 60.0, 45.0, 30.0, 2, 0.8, 0.6, 1.0, 0.35, 0.25),
			Enclosed(110.0, 100.0, 70.0, 40.0, 3, 1.0, 0.85, 1.0, 0.45, 0.4),
		};
	}

	const FCrashBand* SelectCrashBand(const std::vector<FCrashBand>& Bands, ECrashExposure Exposure, double SpeedKmh)
	{
		const FCrashBand* Best = nullptr;
		for (const FCrashBand& Band : Bands)
		{
			if (Band.Exposure == Exposure && SpeedKmh >= Band.MinSpeedKmh && (!Best || Band.MinSpeedKmh > Best->MinSpeedKmh))
			{
				Best = &Band;
			}
		}
		return Best;
	}

	std::vector<FHitOutcome> ResolveCrash(const FCrashInput& Crash, const std::vector<FCrashBand>& Bands, const FInjuryTuning& Tuning, FInjuryRandom& Random)
	{
		std::vector<FHitOutcome> Out;
		const FCrashBand* Band = SelectCrashBand(Bands, Crash.Exposure, Crash.SpeedKmh);
		if (!Band)
		{
			return Out;
		}

		// Protection: a helmet only helps on open vehicles, a seatbelt only in enclosed ones.
		const bool bHelmet = Crash.Exposure == ECrashExposure::Open && Crash.bHelmet;
		const bool bBelt = Crash.Exposure == ECrashExposure::Enclosed && Crash.bSeatbelt;
		const double BodyMultiplier = bBelt ? Band->SeatbeltDamageMultiplier : 1.0;
		const double HeadMultiplier = BodyMultiplier * (bHelmet ? Band->HelmetHeadDamageMultiplier : 1.0);
		double HeadInjuryChance = Band->HeadInjuryChance;
		if (bHelmet)
		{
			HeadInjuryChance *= Band->HelmetHeadInjuryMultiplier;
		}
		if (bBelt)
		{
			HeadInjuryChance *= Band->SeatbeltHeadInjuryMultiplier;
		}

		// Head: blunt trauma, rolled head injury, scalp wounds bleed.
		{
			FHitOutcome Head;
			Head.Part = EBodyPart::Head;
			Head.HealthLoss = Band->HeadDamage * HeadMultiplier;
			const bool bBleed = Random.Roll(Band->BleedChance * (bHelmet ? Band->HelmetHeadDamageMultiplier : 1.0));
			Head.bHeadInjury = Random.Roll(HeadInjuryChance);
			if (bBleed && Head.HealthLoss > 0.0)
			{
				Head.Bleed = Head.HealthLoss >= Tuning.SevereBleedDamage ? EBleedSeverity::Severe : EBleedSeverity::Minor;
			}
			if (Head.HealthLoss > 0.0)
			{
				Out.push_back(Head);
			}
		}

		// Torso: bruising and internal bleeding; ribs are not modelled as fractures.
		{
			FHitOutcome Torso;
			Torso.Part = EBodyPart::Torso;
			Torso.HealthLoss = Band->TorsoDamage * BodyMultiplier;
			const bool bBleed = Random.Roll(Band->BleedChance * (bBelt ? Band->SeatbeltDamageMultiplier : 1.0));
			if (bBleed && Torso.HealthLoss > 0.0)
			{
				Torso.Bleed = Torso.HealthLoss >= Tuning.SevereBleedDamage ? EBleedSeverity::Severe : EBleedSeverity::Minor;
			}
			if (Torso.HealthLoss > 0.0)
			{
				Out.push_back(Torso);
			}
		}

		// Limbs: each hit picks a limb; a limb hit twice keeps one entry with the summed damage.
		static constexpr std::array<EBodyPart, 4> Limbs{EBodyPart::LeftArm, EBodyPart::RightArm, EBodyPart::LeftLeg, EBodyPart::RightLeg};
		for (int Hit = 0; Hit < Band->LimbHits; ++Hit)
		{
			const EBodyPart Part = Limbs[static_cast<std::size_t>(Random.NextIndex(static_cast<int>(Limbs.size())))];
			const double Damage = Band->LimbDamage * BodyMultiplier;
			const bool bBleed = Random.Roll(Band->BleedChance);
			const bool bFracture = Random.Roll(Band->FractureChance * (bBelt ? Band->SeatbeltDamageMultiplier : 1.0));
			FHitOutcome* Existing = nullptr;
			for (FHitOutcome& Entry : Out)
			{
				if (Entry.Part == Part)
				{
					Existing = &Entry;
				}
			}
			if (!Existing)
			{
				FHitOutcome Limb;
				Limb.Part = Part;
				Out.push_back(Limb);
				Existing = &Out.back();
			}
			Existing->HealthLoss += Damage;
			Existing->bFracture = Existing->bFracture || bFracture;
			if (bBleed && Damage > 0.0)
			{
				const EBleedSeverity Severity = Damage >= Tuning.SevereBleedDamage ? EBleedSeverity::Severe : EBleedSeverity::Minor;
				Existing->Bleed = static_cast<int>(Severity) > static_cast<int>(Existing->Bleed) ? Severity : Existing->Bleed;
			}
		}
		return Out;
	}

	FBleedTick TickBleeding(int MinorWounds, int SevereWounds, double DeltaSeconds, const FInjuryTuning& Tuning)
	{
		FBleedTick Out;
		if (DeltaSeconds <= 0.0)
		{
			return Out;
		}
		const double Minor = MinorWounds > 0 ? static_cast<double>(MinorWounds) : 0.0;
		const double Severe = SevereWounds > 0 ? static_cast<double>(SevereWounds) : 0.0;
		Out.HealthLoss = (Minor * Tuning.MinorBleedHealthPerSecond + Severe * Tuning.SevereBleedHealthPerSecond) * DeltaSeconds;
		Out.BloodLoss = Out.HealthLoss * Tuning.BloodLossPerHealth;
		return Out;
	}

	bool ShouldCollapse(double Health, double BloodVolume, const FInjuryTuning& Tuning)
	{
		return Health <= Tuning.DownedHealth || BloodVolume <= Tuning.CollapseBloodVolume;
	}

	int HitsToDown(double Health, double DamagePerHit, const FInjuryTuning& Tuning)
	{
		if (DamagePerHit <= 0.0)
		{
			return 0;
		}
		const double ToLose = Health - Tuning.DownedHealth;
		if (ToLose <= 0.0)
		{
			return 0;
		}
		// Small epsilon so 100 / 50 is exactly 2 hits despite floating point.
		return static_cast<int>(std::ceil(ToLose / DamagePerHit - 1e-9));
	}

	bool NeedsSurgery(const FTreatmentNeeds& Needs, const FInjuryTuning& Tuning)
	{
		return Needs.bSevereTorsoOrHeadBleed || Needs.BloodVolume < Tuning.SurgeryBloodVolume;
	}

	std::vector<FBillLine> ComposeHospitalBill(const FTreatmentNeeds& Needs, const FTreatmentItems& Items, const FInjuryTuning& Tuning)
	{
		std::vector<FBillLine> Lines;
		auto Add = [&Lines](const std::string& ItemId, int Quantity)
		{
			if (Quantity > 0 && !ItemId.empty())
			{
				Lines.push_back({ItemId, Quantity});
			}
		};
		Add(Items.Ambulance, Needs.bAmbulance ? 1 : 0);
		Add(Items.Emergency, Needs.bCollapsed ? 1 : 0);
		Add(Items.Surgery, NeedsSurgery(Needs, Tuning) ? 1 : 0);
		Add(Items.Wound, Needs.OpenWounds);
		Add(Items.Fracture, Needs.Fractures);
		Add(Items.HeadInjury, Needs.bHeadInjury ? 1 : 0);
		return Lines;
	}
}
