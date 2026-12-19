// Copyright DABDABA. All rights reserved.
//
// The firearm rows below mirror data/tables/weapons.json. If a designer changes a weapon, update the row here: the
// tests then show whether the design's time-to-kill rule (D-027) still holds.

#include "DabdabaTest.h"
#include "Rules/CombatRules.h"

using namespace dabdaba::rules;

namespace
{
	FFirearmStats Make(EWeaponClass Class, double Damage, int Pellets, int Magazine, double ReloadS, bool bPerRound, double Rpm, double Mv,
		double Effective, double MaxRange, double FalloffStart, double FalloffMin, double RecV, double RecH, double RecRec, double Hip, double Ads, double Pen)
	{
		FFirearmStats S;
		S.Class = Class;
		S.Damage = Damage;
		S.Pellets = Pellets;
		S.Magazine = Magazine;
		S.ReloadS = ReloadS;
		S.bReloadPerRound = bPerRound;
		S.Rpm = Rpm;
		S.MuzzleVelocityMps = Mv;
		S.EffectiveRangeM = Effective;
		S.MaxRangeM = MaxRange;
		S.FalloffStartM = FalloffStart;
		S.FalloffMinPercent = FalloffMin;
		S.RecoilVerticalDeg = RecV;
		S.RecoilHorizontalDeg = RecH;
		S.RecoilRecoveryDegPerS = RecRec;
		S.SpreadHipDeg = Hip;
		S.SpreadAdsDeg = Ads;
		S.PenetrationMmSteel = Pen;
		return S;
	}

	const FFirearmStats PistolCompact = Make(EWeaponClass::Handgun, 40, 1, 15, 2.1, false, 300, 360, 50, 150, 25, 60, 1.6, 0.6, 9, 2.5, 0.6, 3);
	const FFirearmStats PistolService = Make(EWeaponClass::Handgun, 50, 1, 8, 2.3, false, 240, 255, 45, 120, 20, 60, 2.4, 0.8, 8, 2.8, 0.7, 2);
	const FFirearmStats Revolver = Make(EWeaponClass::Handgun, 45, 1, 6, 3.4, false, 150, 240, 35, 100, 15, 55, 2.8, 0.9, 7, 3.0, 0.8, 2);
	const FFirearmStats Shotgun = Make(EWeaponClass::Shotgun, 11, 9, 5, 0.55, true, 60, 400, 20, 60, 8, 20, 6.0, 1.5, 6, 5.0, 3.5, 1);
	const FFirearmStats Smg = Make(EWeaponClass::Smg, 28, 1, 30, 2.6, false, 750, 390, 70, 200, 30, 55, 1.1, 0.7, 10, 3.5, 1.0, 3);
	const FFirearmStats Carbine = Make(EWeaponClass::Rifle, 38, 1, 30, 2.8, false, 650, 900, 300, 600, 150, 70, 1.4, 0.5, 11, 3.0, 0.3, 8);

	const FFirearmStats* const Handguns[] = {&PistolCompact, &PistolService, &Revolver};
	const FFirearmStats* const AllFirearms[] = {&PistolCompact, &PistolService, &Revolver, &Shotgun, &Smg, &Carbine};

	constexpr double HealthMax = 100.0;
	const FBodyMultipliers Body{};
	const FArmourRules Armour{};

	FArmourState Vest()
	{
		return {true, 100.0};
	}

	// Steel-equivalent thickness from weapons.json "materials_penetration_mm_steel_equivalent".
	constexpr double CarDoor = 2, CarGlass = 1, EngineBlock = 60, WoodDoor = 1, BrickWall = 40, ConcreteWall = 80, SteelShutter = 3;
}

DABDABA_TEST(CombatRules, HandgunDownsUnarmouredInTwoToThreeTorsoHitsOrOneHeadHit)
{
	for (const FFirearmStats* Gun : Handguns)
	{
		// Anywhere inside the weapon's effective range.
		for (double Distance : {1.0, Gun->FalloffStartM, Gun->EffectiveRangeM})
		{
			const FTimeToDown Torso = TimeToDown(*Gun, Distance, EBodyRegion::Torso, {}, Armour, Body, HealthMax);
			DABDABA_CHECK(Torso.Shots >= 2 && Torso.Shots <= 3);
			const FTimeToDown Head = TimeToDown(*Gun, Distance, EBodyRegion::Head, {}, Armour, Body, HealthMax);
			DABDABA_CHECK_EQ(Head.Shots, 1);
		}
	}
	DABDABA_CHECK_EQ(TimeToDown(PistolCompact, 5, EBodyRegion::Torso, {}, Armour, Body, HealthMax).Shots, 3);
	DABDABA_CHECK_EQ(TimeToDown(PistolService, 5, EBodyRegion::Torso, {}, Armour, Body, HealthMax).Shots, 2);
	DABDABA_CHECK_EQ(TimeToDown(Revolver, 5, EBodyRegion::Torso, {}, Armour, Body, HealthMax).Shots, 3);
	// Time: three compact pistol shots at 300 rpm are two intervals of 0.2 s.
	DABDABA_CHECK_NEAR(TimeToDown(PistolCompact, 5, EBodyRegion::Torso, {}, Armour, Body, HealthMax).Seconds, 0.4, 1e-9);
}

DABDABA_TEST(CombatRules, TimeToKillPerBodyPartForEveryFirearm)
{
	struct FExpect
	{
		const FFirearmStats* Gun;
		int Head, Torso, Arm, Leg, TorsoArmoured;
	};
	// At 5 m (no falloff). Armoured torso: handguns are stopped (15% blunt, vest wears 12 per hit, 9 hits before it
	// fails); everything else is halved while the vest lasts.
	const FExpect Expectations[] = {
		{&PistolCompact, 1, 3, 5, 4, 11},
		{&PistolService, 1, 2, 4, 3, 10},
		{&Revolver, 1, 3, 4, 4, 10},
		{&Shotgun, 1, 2, 2, 2, 2},
		{&Smg, 2, 4, 6, 6, 8},
		{&Carbine, 1, 3, 5, 4, 5},
	};
	for (const FExpect& E : Expectations)
	{
		DABDABA_CHECK_EQ(TimeToDown(*E.Gun, 5, EBodyRegion::Head, {}, Armour, Body, HealthMax).Shots, E.Head);
		DABDABA_CHECK_EQ(TimeToDown(*E.Gun, 5, EBodyRegion::Torso, {}, Armour, Body, HealthMax).Shots, E.Torso);
		DABDABA_CHECK_EQ(TimeToDown(*E.Gun, 5, EBodyRegion::Arm, {}, Armour, Body, HealthMax).Shots, E.Arm);
		DABDABA_CHECK_EQ(TimeToDown(*E.Gun, 5, EBodyRegion::Leg, {}, Armour, Body, HealthMax).Shots, E.Leg);
		DABDABA_CHECK_EQ(TimeToDown(*E.Gun, 5, EBodyRegion::Torso, Vest(), Armour, Body, HealthMax).Shots, E.TorsoArmoured);
		// The vest covers only the torso.
		DABDABA_CHECK_EQ(TimeToDown(*E.Gun, 5, EBodyRegion::Head, Vest(), Armour, Body, HealthMax).Shots, E.Head);
	}
	// Every firearm can down a target inside its effective range, and none beyond its maximum range.
	for (const FFirearmStats* Gun : AllFirearms)
	{
		DABDABA_CHECK(TimeToDown(*Gun, Gun->EffectiveRangeM, EBodyRegion::Torso, {}, Armour, Body, HealthMax).Shots > 0);
		DABDABA_CHECK_EQ(TimeToDown(*Gun, Gun->MaxRangeM + 1, EBodyRegion::Torso, {}, Armour, Body, HealthMax).Shots, 0);
	}
}

DABDABA_TEST(CombatRules, ArmourStopsHandgunsAndHalvesRifles)
{
	const FHitOutcome Pistol = ResolveFirearmHit(PistolCompact, 5, EBodyRegion::Torso, Vest(), Armour, Body);
	DABDABA_CHECK(Pistol.bStoppedByArmour);
	DABDABA_CHECK_NEAR(Pistol.Damage, 6.0, 1e-9);
	DABDABA_CHECK_NEAR(Pistol.BleedChance, 0.0, 1e-9);
	DABDABA_CHECK_NEAR(Pistol.ArmourDurabilityLoss, 12.0, 1e-9);

	const FHitOutcome Rifle = ResolveFirearmHit(Carbine, 5, EBodyRegion::Torso, Vest(), Armour, Body);
	DABDABA_CHECK(!Rifle.bStoppedByArmour);
	DABDABA_CHECK_NEAR(Rifle.Damage, 19.0, 1e-9);
	DABDABA_CHECK_NEAR(Rifle.ArmourDurabilityLoss, 25.0, 1e-9);
	DABDABA_CHECK_NEAR(Rifle.BleedChance, 1.0, 1e-9);

	// A worn-out vest protects nothing.
	const FHitOutcome Worn = ResolveFirearmHit(PistolCompact, 5, EBodyRegion::Torso, {true, 0.0}, Armour, Body);
	DABDABA_CHECK(!Worn.bArmourInvolved);
	DABDABA_CHECK_NEAR(Worn.Damage, 40.0, 1e-9);

	FArmourState State = Vest();
	WearArmour(State, Pistol);
	DABDABA_CHECK_NEAR(State.Durability, 88.0, 1e-9);
}

DABDABA_TEST(CombatRules, BodyPartMultipliersAndInjuries)
{
	DABDABA_CHECK_NEAR(ResolveFirearmHit(PistolCompact, 5, EBodyRegion::Head, {}, Armour, Body).Damage, 120.0, 1e-9);
	DABDABA_CHECK_NEAR(ResolveFirearmHit(PistolCompact, 5, EBodyRegion::Arm, {}, Armour, Body).Damage, 24.0, 1e-9);
	DABDABA_CHECK_NEAR(ResolveFirearmHit(PistolCompact, 5, EBodyRegion::Leg, {}, Armour, Body).Damage, 28.0, 1e-9);
	const FHitOutcome Arm = ResolveFirearmHit(PistolCompact, 5, EBodyRegion::Arm, {}, Armour, Body);
	DABDABA_CHECK_NEAR(Arm.FractureChance, 24.0 / 50.0, 1e-9);
	DABDABA_CHECK_NEAR(ResolveFirearmHit(PistolCompact, 5, EBodyRegion::Torso, {}, Armour, Body).FractureChance, 0.0, 1e-9);

	const FHitOutcome Lathi = ResolveMeleeHit(14, EBodyRegion::Head, Body, 5, 8);
	DABDABA_CHECK_NEAR(Lathi.Damage, 42.0, 1e-9);
	DABDABA_CHECK_NEAR(Lathi.BleedChance, 0.05, 1e-9);
	DABDABA_CHECK_NEAR(Lathi.FractureChance, 0.08, 1e-9);
}

DABDABA_TEST(CombatRules, FalloffIsLinearFromStartToMaxRange)
{
	DABDABA_CHECK_NEAR(FalloffMultiplier(PistolCompact, 0), 1.0, 1e-9);
	DABDABA_CHECK_NEAR(FalloffMultiplier(PistolCompact, 25), 1.0, 1e-9);
	DABDABA_CHECK_NEAR(FalloffMultiplier(PistolCompact, 150), 0.6, 1e-9);
	DABDABA_CHECK_NEAR(FalloffMultiplier(PistolCompact, 87.5), 0.8, 1e-9);
	DABDABA_CHECK_NEAR(FalloffMultiplier(PistolCompact, 151), 0.0, 1e-9);
	DABDABA_CHECK_NEAR(FalloffMultiplier(Shotgun, 60), 0.2, 1e-9);
	DABDABA_CHECK_NEAR(FalloffMultiplier(Carbine, 600), 0.7, 1e-9);
	for (const FFirearmStats* Gun : AllFirearms)
	{
		double Previous = 2.0;
		for (double D = 0; D <= Gun->MaxRangeM; D += 5)
		{
			const double M = FalloffMultiplier(*Gun, D);
			DABDABA_CHECK(M <= Previous + 1e-12);
			DABDABA_CHECK(M >= Gun->FalloffMinPercent / 100.0 - 1e-12);
			Previous = M;
		}
	}
}

DABDABA_TEST(CombatRules, PenetrationAgainstMaterials)
{
	// A pistol round does not go through an engine block, a brick wall or a steel shutter.
	DABDABA_CHECK(!Penetrate(PistolCompact.PenetrationMmSteel, PistolCompact.PenetrationMmSteel, EngineBlock).bPassesThrough);
	DABDABA_CHECK(!Penetrate(PistolCompact.PenetrationMmSteel, PistolCompact.PenetrationMmSteel, SteelShutter).bPassesThrough);
	DABDABA_CHECK(!Penetrate(PistolCompact.PenetrationMmSteel, PistolCompact.PenetrationMmSteel, BrickWall).bPassesThrough);
	// It does go through a car door and glass, weakened.
	const FPenetration Door = Penetrate(3, 3, CarDoor);
	DABDABA_CHECK(Door.bPassesThrough);
	DABDABA_CHECK_NEAR(Door.RemainingMm, 1.0, 1e-9);
	DABDABA_CHECK_NEAR(Door.DamageScale, 1.0 / 3.0, 1e-9);
	// A door then glass: 3 - 2 = 1 left, which does not beat 1 mm of glass.
	DABDABA_CHECK(!Penetrate(Door.RemainingMm, 3, CarGlass).bPassesThrough);
	// The service pistol (2 mm) stops in a car door.
	DABDABA_CHECK(!Penetrate(PistolService.PenetrationMmSteel, PistolService.PenetrationMmSteel, CarDoor).bPassesThrough);
	// The carbine goes through a door with three quarters of its power, but never an engine block or concrete.
	const FPenetration CarbineDoor = Penetrate(8, 8, CarDoor);
	DABDABA_CHECK(CarbineDoor.bPassesThrough);
	DABDABA_CHECK_NEAR(CarbineDoor.DamageScale, 0.75, 1e-9);
	DABDABA_CHECK(!Penetrate(8, 8, EngineBlock).bPassesThrough);
	DABDABA_CHECK(!Penetrate(8, 8, ConcreteWall).bPassesThrough);
	DABDABA_CHECK(Penetrate(Shotgun.PenetrationMmSteel, 1, WoodDoor).bPassesThrough == false);
	// Damage after penetration scales down.
	const FHitOutcome Through = ResolveFirearmHit(Carbine, 5, EBodyRegion::Torso, {}, Armour, Body, CarbineDoor.DamageScale);
	DABDABA_CHECK_NEAR(Through.Damage, 28.5, 1e-9);
}

DABDABA_TEST(CombatRules, BallisticsTravelTimeAndDrop)
{
	DABDABA_CHECK_NEAR(TravelTimeS(900, 300), 1.0 / 3.0, 1e-9);
	DABDABA_CHECK_NEAR(DropAtDistanceM(900, 300, -9.81), 0.5 * 9.81 / 9.0, 1e-9);
	DABDABA_CHECK(DropAtDistanceM(PistolService.MuzzleVelocityMps, 100, -9.81) > DropAtDistanceM(Carbine.MuzzleVelocityMps, 100, -9.81));

	// Stepping in small steps matches the closed form.
	FProjectile P;
	P.Velocity = {360.0, 0.0, 0.0};
	for (int Step = 0; Step < 60; ++Step)
	{
		P = StepProjectile(P, 1.0 / 120.0, -9.81);
	}
	DABDABA_CHECK_NEAR(P.TimeS, 0.5, 1e-9);
	DABDABA_CHECK_NEAR(P.Position.X, 180.0, 1e-9);
	DABDABA_CHECK_NEAR(P.Position.Z, -0.5 * 9.81 * 0.25, 1e-9);
	DABDABA_CHECK(P.TravelledM >= 180.0);
}

DABDABA_TEST(CombatRules, FireRateValidation)
{
	// The compact pistol fires 5 rounds a second: shots every 0.2 s are all accepted.
	FFireRateValidator Fair;
	int Accepted = 0;
	for (int Shot = 0; Shot < 30; ++Shot)
	{
		Accepted += TryConsumeShot(Fair, 300, Shot * 0.2) ? 1 : 0;
	}
	DABDABA_CHECK_EQ(Accepted, 30);

	// A rate hack at double speed is cut back to the real rate (plus the burst allowance).
	FFireRateValidator Hacked;
	Accepted = 0;
	for (int Shot = 0; Shot < 40; ++Shot)
	{
		Accepted += TryConsumeShot(Hacked, 300, Shot * 0.1) ? 1 : 0;
	}
	DABDABA_CHECK(Accepted <= 22);
	DABDABA_CHECK(Accepted >= 19);

	// Network jitter: two shots arriving together after a pause are both accepted.
	FFireRateValidator Jitter;
	DABDABA_CHECK(TryConsumeShot(Jitter, 300, 0.0));
	DABDABA_CHECK(TryConsumeShot(Jitter, 300, 0.5));
	DABDABA_CHECK(TryConsumeShot(Jitter, 300, 0.5));
	DABDABA_CHECK(!TryConsumeShot(Jitter, 300, 0.5));
}

DABDABA_TEST(CombatRules, RecoilPatternAndBudget)
{
	// Deterministic and the same on client and server.
	const FRecoilKick A = RecoilKickForShot(Smg, 3, 1234);
	const FRecoilKick B = RecoilKickForShot(Smg, 3, 1234);
	DABDABA_CHECK_NEAR(A.PitchDeg, B.PitchDeg, 0);
	DABDABA_CHECK_NEAR(A.YawDeg, B.YawDeg, 0);
	DABDABA_CHECK_NEAR(RecoilKickForShot(Smg, 0, 1).PitchDeg, 1.1, 1e-9);
	DABDABA_CHECK_NEAR(RecoilKickForShot(Smg, 10, 1).PitchDeg, 1.65, 1e-9);
	DABDABA_CHECK_NEAR(RecoilKickForShot(Smg, 50, 1).PitchDeg, 1.65, 1e-9);
	for (int Shot = 0; Shot < 30; ++Shot)
	{
		DABDABA_CHECK(std::fabs(RecoilKickForShot(Smg, Shot, 99).YawDeg) <= Smg.RecoilHorizontalDeg + 1e-12);
	}

	// Full-auto SMG burst: recoil builds up faster than it recovers, so the budget grows.
	FRecoilState State;
	for (int Shot = 0; Shot < 10; ++Shot)
	{
		ApplyShotRecoil(State, Smg, Shot * 0.08, 7);
	}
	DABDABA_CHECK(State.PitchDeg > 5.0);
	const double Budget = AllowedAimDeviationDeg(Smg, false, State, 1.0);
	DABDABA_CHECK(Budget > Smg.SpreadHipDeg + 5.0);
	// After a second of rest it has fully recovered and the pattern restarts.
	RecoverRecoil(State, Smg, 2.0);
	DABDABA_CHECK_NEAR(State.PitchDeg, 0.0, 1e-12);
	DABDABA_CHECK_NEAR(AllowedAimDeviationDeg(Smg, true, State, 1.0), 2.0, 1e-9);

	// A shot 20 degrees off the server's aim is outside any single-shot budget.
	FRecoilState Fresh;
	ApplyShotRecoil(Fresh, PistolCompact, 0.0, 1);
	DABDABA_CHECK(AngleBetweenDeg({1, 0, 0}, {1, std::tan(20.0 * 3.14159265358979 / 180.0), 0}) > AllowedAimDeviationDeg(PistolCompact, false, Fresh, 2.0));
	DABDABA_CHECK_NEAR(AngleBetweenDeg({1, 0, 0}, {0, 1, 0}), 90.0, 1e-9);
}

DABDABA_TEST(CombatRules, RangeAndMeleeReach)
{
	DABDABA_CHECK(IsWithinRange(PistolCompact, 150));
	DABDABA_CHECK(!IsWithinRange(PistolCompact, 150.5));
	DABDABA_CHECK(IsMeleeInReach(180, 200, 30));
	DABDABA_CHECK(!IsMeleeInReach(120, 200, 30));
}

DABDABA_TEST(CombatRules, LagCompensationHistory)
{
	FPositionHistory History;
	FTimedPosition Out;
	DABDABA_CHECK(!History.Sample(0.0, Out));
	for (int Tick = 0; Tick <= 90; ++Tick)
	{
		const double T = Tick / 30.0;
		History.Record(T, {T * 6.0, 0.0, 0.0}, 0.0);
	}
	DABDABA_CHECK_EQ(History.Num(), FPositionHistory::Capacity);
	DABDABA_CHECK(History.Sample(2.5, Out));
	DABDABA_CHECK_NEAR(Out.Position.X, 15.0, 1e-9);
	DABDABA_CHECK(History.Sample(2.9, Out));
	DABDABA_CHECK_NEAR(Out.Position.X, 17.4, 1e-9);
	// Clamped to the newest sample.
	DABDABA_CHECK(History.Sample(10.0, Out));
	DABDABA_CHECK_NEAR(Out.Position.X, 18.0, 1e-9);
	// Out-of-order samples are ignored.
	History.Record(1.0, {999.0, 0.0, 0.0}, 0.0);
	DABDABA_CHECK(History.Sample(3.0, Out));
	DABDABA_CHECK_NEAR(Out.Position.X, 18.0, 1e-9);

	// Rewinds never go back more than 250 ms, nor into the future.
	DABDABA_CHECK_NEAR(ClampRewindTime(10.0, 9.9), 9.9, 1e-12);
	DABDABA_CHECK_NEAR(ClampRewindTime(10.0, 9.0), 9.75, 1e-12);
	DABDABA_CHECK_NEAR(ClampRewindTime(10.0, 11.0), 10.0, 1e-12);

	// Yaw interpolates the short way round.
	FPositionHistory Turning;
	Turning.Record(0.0, {}, 350.0);
	Turning.Record(1.0, {}, 10.0);
	DABDABA_CHECK(Turning.Sample(0.5, Out));
	DABDABA_CHECK_NEAR(std::fmod(Out.YawDeg + 360.0, 360.0), 0.0, 1e-9);
}

DABDABA_TEST(CombatRules, SegmentCapsuleAndBodyParts)
{
	const FVec3 Center{10.0, 0.0, 0.9};
	// Horizontal shot at chest height hits the front of the capsule (radius 0.35).
	const double T = SegmentCapsuleHit({0.0, 0.0, 1.2}, {20.0, 0.0, 1.2}, Center, 0.9, 0.35);
	DABDABA_CHECK_NEAR(T * 20.0, 9.65, 1e-6);
	// Over the head misses.
	DABDABA_CHECK(SegmentCapsuleHit({0.0, 0.0, 2.0}, {20.0, 0.0, 2.0}, Center, 0.9, 0.35) < 0.0);
	// Too short to reach.
	DABDABA_CHECK(SegmentCapsuleHit({0.0, 0.0, 1.2}, {5.0, 0.0, 1.2}, Center, 0.9, 0.35) < 0.0);
	// Straight down onto the head hits the top cap.
	const double Down = SegmentCapsuleHit({10.0, 0.0, 5.0}, {10.0, 0.0, 0.0}, Center, 0.9, 0.35);
	DABDABA_CHECK_NEAR(Down * 5.0, 5.0 - 1.8, 1e-6);
	// Starting inside counts as an immediate hit.
	DABDABA_CHECK_NEAR(SegmentCapsuleHit(Center, {20.0, 0.0, 0.9}, Center, 0.9, 0.35), 0.0, 1e-12);

	DABDABA_CHECK(ClassifyBodyHit(0.95, 0.0).Region == EBodyRegion::Head);
	DABDABA_CHECK(ClassifyBodyHit(0.7, 0.1).Region == EBodyRegion::Torso);
	DABDABA_CHECK(ClassifyBodyHit(0.7, -0.8).Region == EBodyRegion::Arm);
	DABDABA_CHECK(ClassifyBodyHit(0.7, -0.8).bLeft);
	DABDABA_CHECK(ClassifyBodyHit(0.2, 0.3).Region == EBodyRegion::Leg);
	DABDABA_CHECK(!ClassifyBodyHit(0.2, 0.3).bLeft);
}

DABDABA_TEST(CombatRules, LicencesAndPoliceWeapons)
{
	FCarryFacts Pistol;
	Pistol.bCivilianLicensable = true;
	DABDABA_CHECK(EvaluateCarry(Pistol) == ECarryVerdict::Unlicensed);
	DABDABA_CHECK(IsCarryCrime(EvaluateCarry(Pistol)));
	Pistol.bHasWeaponLicence = true;
	DABDABA_CHECK(EvaluateCarry(Pistol) == ECarryVerdict::Allowed);

	FCarryFacts SmgFacts;
	SmgFacts.bHasWeaponLicence = true;
	DABDABA_CHECK(EvaluateCarry(SmgFacts) == ECarryVerdict::Prohibited);

	FCarryFacts CarbineFacts;
	CarbineFacts.bPoliceIssue = true;
	CarbineFacts.MinPoliceRank = 3;
	CarbineFacts.bIsPolice = true;
	CarbineFacts.bOnDuty = true;
	CarbineFacts.PoliceRank = 2;
	DABDABA_CHECK(EvaluateCarry(CarbineFacts) == ECarryVerdict::PoliceOnly);
	CarbineFacts.PoliceRank = 3;
	DABDABA_CHECK(EvaluateCarry(CarbineFacts) == ECarryVerdict::Allowed);
	CarbineFacts.bOnDuty = false;
	DABDABA_CHECK(EvaluateCarry(CarbineFacts) == ECarryVerdict::PoliceOnly);

	EWeaponClass Class = EWeaponClass::Handgun;
	DABDABA_CHECK(ParseWeaponClass("rifle", Class) && Class == EWeaponClass::Rifle);
	DABDABA_CHECK(!ParseWeaponClass("laser", Class));
}

DABDABA_TEST(CombatRules, AimAssist)
{
	FAimAssistInput Input;
	Input.YawErrorDeg = 4.0;
	Input.PitchErrorDeg = 3.0;
	Input.DistanceM = 20.0;
	Input.Strength = 1.0;
	Input.DeltaS = 0.1;
	const FRecoilKick Pull = AimAssistPull(Input);
	DABDABA_CHECK_NEAR(Pull.YawDeg, 4.0 * 3.0 / 5.0, 1e-9);
	DABDABA_CHECK_NEAR(Pull.PitchDeg, 3.0 * 3.0 / 5.0, 1e-9);
	Input.DeltaS = 10.0;
	DABDABA_CHECK_NEAR(AimAssistPull(Input).YawDeg, 4.0, 1e-9); // never overshoots
	Input.Strength = 0.0;
	DABDABA_CHECK_NEAR(AimAssistPull(Input).YawDeg, 0.0, 0);
	Input.Strength = 1.0;
	Input.YawErrorDeg = 20.0;
	DABDABA_CHECK_NEAR(AimAssistPull(Input).YawDeg, 0.0, 0); // outside the cone
}
