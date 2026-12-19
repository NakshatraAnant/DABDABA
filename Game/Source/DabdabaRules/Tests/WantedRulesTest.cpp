// Copyright DABDABA. All rights reserved.
//
// Levels mirror data/tables/wanted.json.

#include "DabdabaTest.h"
#include "Rules/WantedRules.h"

using namespace dabdaba::rules;

namespace
{
	FFirLevelTable Levels()
	{
		return {
			{1, 180, 0, false, false, 0, false, "bail_level_1", 2},
			{2, 300, 1, true, false, 0, false, "bail_level_2", 5},
			{3, 600, 3, true, true, 0, false, "bail_level_3", 10},
			{4, 900, 5, true, true, 6, false, "bail_level_4", 20},
			{5, -1, 8, true, true, 6, true, "", 30},
		};
	}

	constexpr double Day = 14400.0;
}

DABDABA_TEST(WantedRules, CrimesRaiseTheLevelToTheHighest)
{
	FWantedState State;
	const FEscalationRules Rules;
	DABDABA_CHECK_EQ(ApplyCrime(State, 1, 1000, 4, Rules), 1);
	DABDABA_CHECK_EQ(ApplyCrime(State, 3, 1010, 4, Rules), 3);
	// A lesser crime never lowers it.
	DABDABA_CHECK_EQ(ApplyCrime(State, 2, 1020, 4, Rules), 3);
	DABDABA_CHECK_EQ(ApplyCrime(State, 0, 1030, 4, Rules), 3);
}

DABDABA_TEST(WantedRules, RepeatedLevelFourEscalatesToFiveOnlyWhenEnabled)
{
	const FEscalationRules Rules;
	FWantedState Off;
	DABDABA_CHECK_EQ(ApplyCrime(Off, 4, 1000, 4, Rules), 4);
	// Version 1: law.max_fir_level = 4 keeps level 5 switched off (D-024).
	DABDABA_CHECK_EQ(ApplyCrime(Off, 4, 2000, 4, Rules), 4);

	FWantedState On;
	DABDABA_CHECK_EQ(ApplyCrime(On, 4, 1000, 5, Rules), 4);
	DABDABA_CHECK_EQ(ApplyCrime(On, 4, 2000, 5, Rules), 5);

	// Outside the one-game-day window the earlier level-4 crime no longer counts.
	FWantedState Late;
	ApplyCrime(Late, 4, 1000, 5, Rules);
	Late.Level = 0;
	DABDABA_CHECK_EQ(ApplyCrime(Late, 4, 1000 + Day + 1, 5, Rules), 4);
}

DABDABA_TEST(WantedRules, ClearingOutOfSight)
{
	const FFirLevelTable Table = Levels();
	FWantedState State;
	ApplyCrime(State, 1, 0, 4, {});
	// Seen by police: the clock does not run.
	DABDABA_CHECK(!TickWantedClearing(State, 100, true, Table));
	DABDABA_CHECK_NEAR(State.SecondsOutOfSight, 0, 0);
	DABDABA_CHECK(!TickWantedClearing(State, 100, false, Table));
	DABDABA_CHECK_NEAR(ClearingProgress(State, Table), 100.0 / 180.0, 1e-9);
	// Spotted again resets it.
	TickWantedClearing(State, 1, true, Table);
	DABDABA_CHECK(!TickWantedClearing(State, 179, false, Table));
	DABDABA_CHECK(TickWantedClearing(State, 1, false, Table));
	DABDABA_CHECK_EQ(State.Level, 0);

	// Each level takes its own time.
	FWantedState Four;
	ApplyCrime(Four, 4, 0, 4, {});
	DABDABA_CHECK(!TickWantedClearing(Four, 899, false, Table));
	DABDABA_CHECK(TickWantedClearing(Four, 1, false, Table));

	// Level 5 never clears out of sight.
	FWantedState Five;
	Five.Level = 5;
	DABDABA_CHECK(!TickWantedClearing(Five, 1e9, false, Table));
	DABDABA_CHECK_EQ(Five.Level, 5);
	DABDABA_CHECK_NEAR(ClearingProgress(Five, Table), 0.0, 0);

	// A new crime restarts the clock.
	FWantedState Again;
	ApplyCrime(Again, 2, 0, 4, {});
	TickWantedClearing(Again, 250, false, Table);
	ApplyCrime(Again, 1, 10, 4, {});
	DABDABA_CHECK_NEAR(Again.SecondsOutOfSight, 0, 0);

	ResetWanted(Again);
	DABDABA_CHECK_EQ(Again.Level, 0);
}

DABDABA_TEST(WantedRules, NpcBackfillScalesWithPlayerPolice)
{
	const FFirLevelTable Table = Levels();
	DABDABA_CHECK_EQ(NpcUnitsToDispatch(*FindFirLevel(Table, 1), 0, 2), 0);
	DABDABA_CHECK_EQ(NpcUnitsToDispatch(*FindFirLevel(Table, 3), 0, 2), 3);
	DABDABA_CHECK_EQ(NpcUnitsToDispatch(*FindFirLevel(Table, 3), 2, 2), 2);
	DABDABA_CHECK_EQ(NpcUnitsToDispatch(*FindFirLevel(Table, 3), 20, 2), 1);
	DABDABA_CHECK_EQ(NpcUnitsToDispatch(*FindFirLevel(Table, 4), 4, 2), 3);
	DABDABA_CHECK(NpcYieldsArrest(true));
	DABDABA_CHECK(!NpcYieldsArrest(false));
	DABDABA_CHECK(FindFirLevel(Table, 3)->bRoadblocks);
	DABDABA_CHECK(!FindFirLevel(Table, 2)->bRoadblocks);
	DABDABA_CHECK_EQ(FindFirLevel(Table, 4)->SpecialUnitMinRank, 6);
	DABDABA_CHECK(FindFirLevel(Table, 9) == nullptr);
}

DABDABA_TEST(WantedRules, BailAndJail)
{
	const FFirLevelTable Table = Levels();
	DABDABA_CHECK_EQ(BailItemForLevel(Table, 3), std::string("bail_level_3"));
	DABDABA_CHECK(BailItemForLevel(Table, 5).empty());
	DABDABA_CHECK_EQ(JailMinutesForLevel(Table, 2), 5);
	DABDABA_CHECK_EQ(JailMinutesForLevel(Table, 4), 20);
	DABDABA_CHECK_EQ(JailMinutesForLevel(Table, 0), 0);
	DABDABA_CHECK_NEAR(JailSecondsRemaining(1000, 10, 1000, 0), 600, 1e-9);
	DABDABA_CHECK_NEAR(JailSecondsRemaining(1000, 10, 1300, 0), 300, 1e-9);
	DABDABA_CHECK_NEAR(JailSecondsRemaining(1000, 10, 1300, 1), 240, 1e-9);
	// Only one minute per sentence can be skipped.
	DABDABA_CHECK_NEAR(JailSecondsRemaining(1000, 10, 1300, 5), 240, 1e-9);
	DABDABA_CHECK_NEAR(JailSecondsRemaining(1000, 10, 99999, 0), 0, 0);
}

DABDABA_TEST(WantedRules, NewPlayerProtectionAndRandomKilling)
{
	DABDABA_CHECK(IsProtectedFromAttack(true, false));
	DABDABA_CHECK(!IsProtectedFromAttack(true, true));
	DABDABA_CHECK(!IsProtectedFromAttack(false, false));

	FKillContext None;
	DABDABA_CHECK(!HasRoleplayContext(None));
	FKillContext SelfDefence;
	SelfDefence.bVictimAttackedKiller = true;
	DABDABA_CHECK(HasRoleplayContext(SelfDefence));
	FKillContext Police;
	Police.bLawfulPoliceForce = true;
	DABDABA_CHECK(HasRoleplayContext(Police));
	FKillContext Argument;
	Argument.bRecentInteraction = true;
	DABDABA_CHECK(HasRoleplayContext(Argument));
}

DABDABA_TEST(WantedRules, PursuitAndRoadblocks)
{
	FPursuitInput Ahead;
	Ahead.TargetX = 100.0;
	const FDriveInputs Straight = ComputePursuitInputs(Ahead);
	DABDABA_CHECK_NEAR(Straight.Steering, 0.0, 1e-9);
	DABDABA_CHECK(Straight.Throttle > 0.9);

	FPursuitInput Left = Ahead;
	Left.TargetX = 0.0;
	Left.TargetY = 100.0;
	DABDABA_CHECK_NEAR(ComputePursuitInputs(Left).Steering, 1.0, 1e-9);

	FPursuitInput TooFast = Ahead;
	TooFast.TargetX = 5.0;
	TooFast.SpeedKmh = 80.0;
	const FDriveInputs Slow = ComputePursuitInputs(TooFast);
	DABDABA_CHECK(Slow.Brake > 0.5);
	DABDABA_CHECK_NEAR(Slow.Throttle, 0.0, 0);

	double X = 0, Y = 0;
	RoadblockPoint(0, 0, 20, 0, 8, 100, X, Y);
	DABDABA_CHECK_NEAR(X, 160, 1e-9);
	RoadblockPoint(0, 0, 5, 0, 8, 100, X, Y);
	DABDABA_CHECK_NEAR(X, 100, 1e-9);
	RoadblockPoint(3, 4, 0, 0, 8, 100, X, Y);
	DABDABA_CHECK_NEAR(X, 3, 0);
	DABDABA_CHECK_NEAR(Y, 4, 0);
}

DABDABA_TEST(Wanted, CanHarmAsksEveryProtection)
{
	FHarmFacts Facts;
	DABDABA_CHECK(CanHarm(Facts));

	// The history policy wins over everything, also for NPC victims and for victims who fight back.
	Facts.bHistoryPolicyAllows = false;
	DABDABA_CHECK(!CanHarm(Facts));
	Facts.bVictimIsPlayer = true;
	Facts.bVictimEngaged = true;
	DABDABA_CHECK(!CanHarm(Facts));

	Facts = FHarmFacts{};
	Facts.bVictimCanBeDamaged = false;
	DABDABA_CHECK(!CanHarm(Facts));

	Facts = FHarmFacts{};
	Facts.bInSafeZone = true;
	DABDABA_CHECK(!CanHarm(Facts));

	Facts = FHarmFacts{};
	Facts.bVictimIsPlayer = true;
	Facts.bVictimNewPlayerProtected = true;
	DABDABA_CHECK(!CanHarm(Facts));
	Facts.bVictimEngaged = true;
	DABDABA_CHECK(CanHarm(Facts));
}
