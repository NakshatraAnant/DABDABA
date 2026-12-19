// Copyright DABDABA. All rights reserved.

#include "DabdabaTest.h"
#include "Rules/InjuryRules.h"

#include <map>

using namespace dabdaba::rules;
using namespace dabdaba::rules::injury;

namespace
{
	// weapons.json numbers (health_max 100, body_part_multipliers, armour). The data build validates the same rule.
	constexpr double HealthMax = 100.0;
	constexpr double HeadMultiplier = 3.0;
	constexpr double ArmMultiplier = 0.6;
	constexpr double LegMultiplier = 0.7;
	constexpr double HandgunBluntPercent = 15.0;
	constexpr double RifleReductionPercent = 50.0;

	struct FCrashStats
	{
		int HeadInjuries = 0;
		int Fractures = 0;
		int Collapses = 0;
		double TotalDamage = 0.0;
	};

	FCrashStats RunCrashes(const FCrashInput& Crash, int Runs)
	{
		const std::vector<FCrashBand> Bands = MakeDefaultCrashBands();
		const FInjuryTuning Tuning;
		FCrashStats Stats;
		for (int Seed = 1; Seed <= Runs; ++Seed)
		{
			FInjuryRandom Random(static_cast<std::uint64_t>(Seed));
			double Damage = 0.0;
			for (const FHitOutcome& Outcome : ResolveCrash(Crash, Bands, Tuning, Random))
			{
				Damage += Outcome.HealthLoss;
				Stats.HeadInjuries += Outcome.bHeadInjury ? 1 : 0;
				Stats.Fractures += Outcome.bFracture ? 1 : 0;
			}
			Stats.TotalDamage += Damage;
			Stats.Collapses += ShouldCollapse(HealthMax - Damage, 100.0, Tuning) ? 1 : 0;
		}
		return Stats;
	}
}

DABDABA_TEST(Injury, SeededRandomIsReproducibleAndUniform)
{
	FInjuryRandom A(42);
	FInjuryRandom B(42);
	for (int Index = 0; Index < 100; ++Index)
	{
		DABDABA_CHECK_EQ(A.NextU64(), B.NextU64());
	}
	FInjuryRandom C(7);
	int Hits = 0;
	for (int Index = 0; Index < 20000; ++Index)
	{
		const double Value = C.NextUnit();
		DABDABA_CHECK(Value >= 0.0 && Value < 1.0);
		Hits += C.Roll(0.25) ? 1 : 0;
	}
	DABDABA_CHECK_NEAR(Hits / 20000.0, 0.25, 0.02);
	DABDABA_CHECK(!C.Roll(0.0));
	DABDABA_CHECK(C.Roll(1.0));
}

DABDABA_TEST(Injury, HandgunTimeToKillMatchesDesign)
{
	// Game design: a handgun downs an unarmoured player in 2-3 torso hits, or 1 to the head (D-027).
	const FInjuryTuning Tuning;
	const double Handguns[] = {40.0, 50.0, 45.0}; // pistol_compact, pistol_service, revolver_32
	for (double Damage : Handguns)
	{
		const int Torso = HitsToDown(HealthMax, Damage, Tuning);
		DABDABA_CHECK(Torso >= 2 && Torso <= 3);
		DABDABA_CHECK_EQ(HitsToDown(HealthMax, Damage * HeadMultiplier, Tuning), 1);
		DABDABA_CHECK(HitsToDown(HealthMax, Damage * ArmMultiplier, Tuning) > Torso);
		DABDABA_CHECK(HitsToDown(HealthMax, Damage * LegMultiplier, Tuning) > Torso);
	}
	DABDABA_CHECK_EQ(HitsToDown(HealthMax, 40.0, Tuning), 3);
	DABDABA_CHECK_EQ(HitsToDown(HealthMax, 50.0, Tuning), 2);
}

DABDABA_TEST(Injury, ArmourChangesTimeToKill)
{
	const FInjuryTuning Tuning;
	// Armour stops handgun rounds to the torso: only 15% blunt damage.
	DABDABA_CHECK_EQ(HitsToDown(HealthMax, 40.0 * HandgunBluntPercent / 100.0, Tuning), 17);
	// Rifle damage is halved: the carbine needs twice as many hits.
	const int Unarmoured = HitsToDown(HealthMax, 38.0, Tuning);
	const int Armoured = HitsToDown(HealthMax, 38.0 * (100.0 - RifleReductionPercent) / 100.0, Tuning);
	DABDABA_CHECK_EQ(Unarmoured, 3);
	DABDABA_CHECK_EQ(Armoured, 6);
	// Shotgun at point blank: 9 pellets x 11 = 99, two shots.
	DABDABA_CHECK_EQ(HitsToDown(HealthMax, 9.0 * 11.0, Tuning), 2);
	DABDABA_CHECK_EQ(HitsToDown(HealthMax, 0.0, Tuning), 0);
}

DABDABA_TEST(Injury, BulletsBleedArmourDoesNot)
{
	const FInjuryTuning Tuning;
	FInjuryRandom Random(1);
	FHitInput Hit;
	Hit.Part = EBodyPart::Torso;
	Hit.Damage = 40.0;
	Hit.BleedChance = 1.0;
	FHitOutcome Outcome = ResolveHit(Hit, Tuning, Random);
	DABDABA_CHECK(Outcome.Bleed == EBleedSeverity::Severe);
	DABDABA_CHECK(!Outcome.bFracture);
	DABDABA_CHECK_EQ(Outcome.HealthLoss, 40.0);

	Hit.Damage = 10.0;
	DABDABA_CHECK(ResolveHit(Hit, Tuning, Random).Bleed == EBleedSeverity::Minor);

	Hit.bStoppedByArmour = true;
	Hit.Damage = 6.0;
	Hit.FractureChance = 1.0;
	Outcome = ResolveHit(Hit, Tuning, Random);
	DABDABA_CHECK(Outcome.Bleed == EBleedSeverity::None);
	DABDABA_CHECK(!Outcome.bFracture);
}

DABDABA_TEST(Injury, FracturesOnlyOnLimbs)
{
	const FInjuryTuning Tuning;
	FInjuryRandom Random(3);
	FHitInput Hit;
	Hit.Damage = 16.0;
	Hit.FractureChance = 1.0;
	for (int Part = 0; Part < BodyPartCount; ++Part)
	{
		Hit.Part = static_cast<EBodyPart>(Part);
		const FHitOutcome Outcome = ResolveHit(Hit, Tuning, Random);
		DABDABA_CHECK_EQ(Outcome.bFracture, IsLimb(Hit.Part));
	}
}

DABDABA_TEST(Injury, HeadHitsCauseHeadInjury)
{
	const FInjuryTuning Tuning;
	FInjuryRandom Random(9);
	FHitInput Hit;
	Hit.Part = EBodyPart::Head;
	Hit.Damage = 14.0;
	DABDABA_CHECK(!ResolveHit(Hit, Tuning, Random).bHeadInjury);
	Hit.Damage = 15.0;
	DABDABA_CHECK(ResolveHit(Hit, Tuning, Random).bHeadInjury);
	Hit.Part = EBodyPart::Torso;
	DABDABA_CHECK(!ResolveHit(Hit, Tuning, Random).bHeadInjury);
}

DABDABA_TEST(Injury, HitRollsFollowTheChance)
{
	const FInjuryTuning Tuning;
	FHitInput Hit;
	Hit.Part = EBodyPart::LeftLeg;
	Hit.Damage = 16.0;
	Hit.BleedChance = 0.05; // bat
	Hit.FractureChance = 0.10;
	int Bleeds = 0;
	int Fractures = 0;
	for (int Seed = 1; Seed <= 5000; ++Seed)
	{
		FInjuryRandom Random(static_cast<std::uint64_t>(Seed));
		const FHitOutcome Outcome = ResolveHit(Hit, Tuning, Random);
		Bleeds += Outcome.Bleed != EBleedSeverity::None ? 1 : 0;
		Fractures += Outcome.bFracture ? 1 : 0;
	}
	DABDABA_CHECK_NEAR(Bleeds / 5000.0, 0.05, 0.015);
	DABDABA_CHECK_NEAR(Fractures / 5000.0, 0.10, 0.02);
}

DABDABA_TEST(Injury, CrashBandSelection)
{
	const std::vector<FCrashBand> Bands = MakeDefaultCrashBands();
	DABDABA_CHECK(SelectCrashBand(Bands, ECrashExposure::Open, 10.0) == nullptr);
	DABDABA_CHECK_EQ(SelectCrashBand(Bands, ECrashExposure::Open, 40.0)->MinSpeedKmh, 30.0);
	DABDABA_CHECK_EQ(SelectCrashBand(Bands, ECrashExposure::Open, 200.0)->MinSpeedKmh, 80.0);
	DABDABA_CHECK(SelectCrashBand(Bands, ECrashExposure::Enclosed, 20.0) == nullptr);
	DABDABA_CHECK_EQ(SelectCrashBand(Bands, ECrashExposure::Enclosed, 60.0)->MinSpeedKmh, 50.0);
	FInjuryRandom Random(1);
	DABDABA_CHECK(ResolveCrash({12.0, ECrashExposure::Open, false, false}, Bands, FInjuryTuning{}, Random).empty());
}

DABDABA_TEST(Injury, CrashIsDeterministicPerSeed)
{
	const std::vector<FCrashBand> Bands = MakeDefaultCrashBands();
	const FCrashInput Crash{40.0, ECrashExposure::Open, true, false};
	FInjuryRandom A(1234);
	FInjuryRandom B(1234);
	const std::vector<FHitOutcome> First = ResolveCrash(Crash, Bands, FInjuryTuning{}, A);
	const std::vector<FHitOutcome> Second = ResolveCrash(Crash, Bands, FInjuryTuning{}, B);
	DABDABA_CHECK_EQ(First.size(), Second.size());
	for (std::size_t Index = 0; Index < First.size() && Index < Second.size(); ++Index)
	{
		DABDABA_CHECK(First[Index].Part == Second[Index].Part);
		DABDABA_CHECK_EQ(First[Index].HealthLoss, Second[Index].HealthLoss);
		DABDABA_CHECK_EQ(First[Index].bFracture, Second[Index].bFracture);
		DABDABA_CHECK(First[Index].Bleed == Second[Index].Bleed);
	}
}

DABDABA_TEST(Injury, ScooterCrashAtFortyWithHelmetIsSurvivable)
{
	// Health mockup: "after a scooter crash at 40 km/h", "Helmet saved you from a head injury".
	const FCrashStats WithHelmet = RunCrashes({40.0, ECrashExposure::Open, true, false}, 2000);
	const FCrashStats NoHelmet = RunCrashes({40.0, ECrashExposure::Open, false, false}, 2000);
	DABDABA_CHECK_EQ(WithHelmet.Collapses, 0);
	DABDABA_CHECK(WithHelmet.HeadInjuries * 4 < NoHelmet.HeadInjuries);
	DABDABA_CHECK(WithHelmet.TotalDamage < NoHelmet.TotalDamage);
	DABDABA_CHECK_NEAR(NoHelmet.HeadInjuries / 2000.0, 0.6, 0.05);
	DABDABA_CHECK(WithHelmet.Fractures > 0);
}

DABDABA_TEST(Injury, CrashMatrixSpeedHelmetSeatbelt)
{
	// Damage grows with speed for every protection combination.
	const double OpenSpeeds[] = {20.0, 40.0, 60.0, 90.0};
	for (bool bHelmet : {false, true})
	{
		double Previous = 0.0;
		for (double Speed : OpenSpeeds)
		{
			const FCrashStats Stats = RunCrashes({Speed, ECrashExposure::Open, bHelmet, false}, 300);
			DABDABA_CHECK(Stats.TotalDamage > Previous);
			Previous = Stats.TotalDamage;
		}
	}
	const double CarSpeeds[] = {30.0, 60.0, 90.0, 120.0};
	for (bool bBelt : {false, true})
	{
		double Previous = 0.0;
		for (double Speed : CarSpeeds)
		{
			const FCrashStats Stats = RunCrashes({Speed, ECrashExposure::Enclosed, false, bBelt}, 300);
			DABDABA_CHECK(Stats.TotalDamage > Previous);
			Previous = Stats.TotalDamage;
		}
	}
	// Seatbelt: a 60 km/h car crash is survivable belted and usually serious unbelted.
	const FCrashStats Belted = RunCrashes({60.0, ECrashExposure::Enclosed, false, true}, 1000);
	const FCrashStats Unbelted = RunCrashes({60.0, ECrashExposure::Enclosed, false, false}, 1000);
	DABDABA_CHECK_EQ(Belted.Collapses, 0);
	DABDABA_CHECK(Belted.TotalDamage * 2.0 < Unbelted.TotalDamage);
	DABDABA_CHECK(Belted.HeadInjuries * 3 < Unbelted.HeadInjuries);
	// Protection only counts where it applies: a helmet in a car or a seatbelt on a scooter changes nothing.
	const FCrashStats CarHelmet = RunCrashes({60.0, ECrashExposure::Enclosed, true, false}, 500);
	const FCrashStats CarPlain = RunCrashes({60.0, ECrashExposure::Enclosed, false, false}, 500);
	DABDABA_CHECK_NEAR(CarHelmet.TotalDamage, CarPlain.TotalDamage, 1e-6);
	const FCrashStats ScooterBelt = RunCrashes({40.0, ECrashExposure::Open, false, true}, 500);
	const FCrashStats ScooterPlain = RunCrashes({40.0, ECrashExposure::Open, false, false}, 500);
	DABDABA_CHECK_NEAR(ScooterBelt.TotalDamage, ScooterPlain.TotalDamage, 1e-6);
	// Highway speed on a bike without a helmet always collapses.
	DABDABA_CHECK_EQ(RunCrashes({90.0, ECrashExposure::Open, false, false}, 200).Collapses, 200);
}

DABDABA_TEST(Injury, BleedingDrainsHealthAndBloodUntilCollapse)
{
	const FInjuryTuning Tuning;
	const FBleedTick Minute = TickBleeding(1, 1, 60.0, Tuning);
	DABDABA_CHECK_NEAR(Minute.HealthLoss, 60.0 * (0.1 + 0.4), 1e-9);
	DABDABA_CHECK_NEAR(Minute.BloodLoss, Minute.HealthLoss, 1e-9);
	DABDABA_CHECK_EQ(TickBleeding(0, 0, 60.0, Tuning).HealthLoss, 0.0);
	DABDABA_CHECK_EQ(TickBleeding(2, 0, -1.0, Tuning).HealthLoss, 0.0);
	DABDABA_CHECK(!ShouldCollapse(50.0, 80.0, Tuning));
	DABDABA_CHECK(ShouldCollapse(0.0, 80.0, Tuning));
	DABDABA_CHECK(ShouldCollapse(50.0, 40.0, Tuning));
}

DABDABA_TEST(Injury, HospitalBillComposition)
{
	const FInjuryTuning Tuning;
	const FTreatmentItems Items;
	const std::map<std::string, int> Prices{{"hosp_emergency", 3000}, {"hosp_bleeding", 800}, {"hosp_fracture", 4500},
		{"hosp_head_injury", 2500}, {"hosp_surgery", 12000}, {"svc_ambulance", 500}};
	auto PriceOf = [&Prices](const std::string& Id) { const auto It = Prices.find(Id); return It == Prices.end() ? 0 : It->second; };

	// Health mockup: arm bandaged with the kit, right leg fracture: "Hospital · ~₹4,500".
	FTreatmentNeeds Mockup;
	Mockup.Fractures = 1;
	std::vector<FBillLine> Lines = ComposeHospitalBill(Mockup, Items, Tuning);
	DABDABA_CHECK_EQ(Lines.size(), static_cast<std::size_t>(1));
	DABDABA_CHECK_EQ(EstimateBill(Lines, PriceOf), 4500);

	// Collapse after a shooting, brought by ambulance: emergency, surgery, two wounds, head injury.
	FTreatmentNeeds Shooting;
	Shooting.bCollapsed = true;
	Shooting.bAmbulance = true;
	Shooting.OpenWounds = 2;
	Shooting.bHeadInjury = true;
	Shooting.bSevereTorsoOrHeadBleed = true;
	Shooting.BloodVolume = 45.0;
	Lines = ComposeHospitalBill(Shooting, Items, Tuning);
	DABDABA_CHECK_EQ(Lines.size(), static_cast<std::size_t>(5));
	DABDABA_CHECK_EQ(Lines[0].ItemId, std::string("svc_ambulance"));
	DABDABA_CHECK_EQ(Lines[1].ItemId, std::string("hosp_emergency"));
	DABDABA_CHECK_EQ(Lines[2].ItemId, std::string("hosp_surgery"));
	DABDABA_CHECK_EQ(Lines[3].Quantity, 2);
	DABDABA_CHECK_EQ(EstimateBill(Lines, PriceOf), 500 + 3000 + 12000 + 1600 + 2500);

	// Low blood alone means surgery; nothing wrong means no bill.
	FTreatmentNeeds LowBlood;
	LowBlood.BloodVolume = 50.0;
	DABDABA_CHECK(NeedsSurgery(LowBlood, Tuning));
	DABDABA_CHECK(ComposeHospitalBill(FTreatmentNeeds{}, Items, Tuning).empty());
}
