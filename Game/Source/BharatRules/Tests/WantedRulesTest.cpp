// Copyright [Working title]. All rights reserved.
//
// Levels mirror data/tables/wanted.json.

#include "BharatTest.h"
#include "Rules/WantedRules.h"

using namespace bharat::rules;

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

BHARAT_TEST(WantedRules, CrimesRaiseTheLevelToTheHighest)
{
	FWantedState State;
	const FEscalationRules Rules;
	BHARAT_CHECK_EQ(ApplyCrime(State, 1, 1000, 4, Rules), 1);
	BHARAT_CHECK_EQ(ApplyCrime(State, 3, 1010, 4, Rules), 3);
	// A lesser crime never lowers it.
	BHARAT_CHECK_EQ(ApplyCrime(State, 2, 1020, 4, Rules), 3);
	BHARAT_CHECK_EQ(ApplyCrime(State, 0, 1030, 4, Rules), 3);
}

BHARAT_TEST(WantedRules, RepeatedLevelFourEscalatesToFiveOnlyWhenEnabled)
{
	const FEscalationRules Rules;
	FWantedState Off;
	BHARAT_CHECK_EQ(ApplyCrime(Off, 4, 1000, 4, Rules), 4);
	// Version 1: law.max_fir_level = 4 keeps level 5 switched off (D-024).
	BHARAT_CHECK_EQ(ApplyCrime(Off, 4, 2000, 4, Rules), 4);

	FWantedState On;
	BHARAT_CHECK_EQ(ApplyCrime(On, 4, 1000, 5, Rules), 4);
	BHARAT_CHECK_EQ(ApplyCrime(On, 4, 2000, 5, Rules), 5);

	// Outside the one-game-day window the earlier level-4 crime no longer counts.
	FWantedState Late;
	ApplyCrime(Late, 4, 1000, 5, Rules);
	Late.Level = 0;
	BHARAT_CHECK_EQ(ApplyCrime(Late, 4, 1000 + Day + 1, 5, Rules), 4);
}

BHARAT_TEST(WantedRules, ClearingOutOfSight)
{
	const FFirLevelTable Table = Levels();
	FWantedState State;
	ApplyCrime(State, 1, 0, 4, {});
	// Seen by police: the clock does not run.
	BHARAT_CHECK(!TickWantedClearing(State, 100, true, Table));
	BHARAT_CHECK_NEAR(State.SecondsOutOfSight, 0, 0);
	BHARAT_CHECK(!TickWantedClearing(State, 100, false, Table));
	BHARAT_CHECK_NEAR(ClearingProgress(State, Table), 100.0 / 180.0, 1e-9);
	// Spotted again resets it.
	TickWantedClearing(State, 1, true, Table);
	BHARAT_CHECK(!TickWantedClearing(State, 179, false, Table));
	BHARAT_CHECK(TickWantedClearing(State, 1, false, Table));
	BHARAT_CHECK_EQ(State.Level, 0);

	// Each level takes its own time.
	FWantedState Four;
	ApplyCrime(Four, 4, 0, 4, {});
	BHARAT_CHECK(!TickWantedClearing(Four, 899, false, Table));
	BHARAT_CHECK(TickWantedClearing(Four, 1, false, Table));

	// Level 5 never clears out of sight.
	FWantedState Five;
	Five.Level = 5;
	BHARAT_CHECK(!TickWantedClearing(Five, 1e9, false, Table));
	BHARAT_CHECK_EQ(Five.Level, 5);
	BHARAT_CHECK_NEAR(ClearingProgress(Five, Table), 0.0, 0);

	// A new crime restarts the clock.
	FWantedState Again;
	ApplyCrime(Again, 2, 0, 4, {});
	TickWantedClearing(Again, 250, false, Table);
	ApplyCrime(Again, 1, 10, 4, {});
	BHARAT_CHECK_NEAR(Again.SecondsOutOfSight, 0, 0);

	ResetWanted(Again);
	BHARAT_CHECK_EQ(Again.Level, 0);
}

BHARAT_TEST(WantedRules, NpcBackfillScalesWithPlayerPolice)
{
	const FFirLevelTable Table = Levels();
	BHARAT_CHECK_EQ(NpcUnitsToDispatch(*FindFirLevel(Table, 1), 0, 2), 0);
	BHARAT_CHECK_EQ(NpcUnitsToDispatch(*FindFirLevel(Table, 3), 0, 2), 3);
	BHARAT_CHECK_EQ(NpcUnitsToDispatch(*FindFirLevel(Table, 3), 2, 2), 2);
	BHARAT_CHECK_EQ(NpcUnitsToDispatch(*FindFirLevel(Table, 3), 20, 2), 1);
	BHARAT_CHECK_EQ(NpcUnitsToDispatch(*FindFirLevel(Table, 4), 4, 2), 3);
	BHARAT_CHECK(NpcYieldsArrest(true));
	BHARAT_CHECK(!NpcYieldsArrest(false));
	BHARAT_CHECK(FindFirLevel(Table, 3)->bRoadblocks);
	BHARAT_CHECK(!FindFirLevel(Table, 2)->bRoadblocks);
	BHARAT_CHECK_EQ(FindFirLevel(Table, 4)->SpecialUnitMinRank, 6);
	BHARAT_CHECK(FindFirLevel(Table, 9) == nullptr);
}

BHARAT_TEST(WantedRules, BailAndJail)
{
	const FFirLevelTable Table = Levels();
	BHARAT_CHECK_EQ(BailItemForLevel(Table, 3), std::string("bail_level_3"));
	BHARAT_CHECK(BailItemForLevel(Table, 5).empty());
	BHARAT_CHECK_EQ(JailMinutesForLevel(Table, 2), 5);
	BHARAT_CHECK_EQ(JailMinutesForLevel(Table, 4), 20);
	BHARAT_CHECK_EQ(JailMinutesForLevel(Table, 0), 0);
	BHARAT_CHECK_NEAR(JailSecondsRemaining(1000, 10, 1000, 0), 600, 1e-9);
	BHARAT_CHECK_NEAR(JailSecondsRemaining(1000, 10, 1300, 0), 300, 1e-9);
	BHARAT_CHECK_NEAR(JailSecondsRemaining(1000, 10, 1300, 1), 240, 1e-9);
	// Only one minute per sentence can be skipped.
	BHARAT_CHECK_NEAR(JailSecondsRemaining(1000, 10, 1300, 5), 240, 1e-9);
	BHARAT_CHECK_NEAR(JailSecondsRemaining(1000, 10, 99999, 0), 0, 0);
}

BHARAT_TEST(WantedRules, NewPlayerProtectionAndRandomKilling)
{
	BHARAT_CHECK(IsProtectedFromAttack(true, false));
	BHARAT_CHECK(!IsProtectedFromAttack(true, true));
	BHARAT_CHECK(!IsProtectedFromAttack(false, false));

	FKillContext None;
	BHARAT_CHECK(!HasRoleplayContext(None));
	FKillContext SelfDefence;
	SelfDefence.bVictimAttackedKiller = true;
	BHARAT_CHECK(HasRoleplayContext(SelfDefence));
	FKillContext Police;
	Police.bLawfulPoliceForce = true;
	BHARAT_CHECK(HasRoleplayContext(Police));
	FKillContext Argument;
	Argument.bRecentInteraction = true;
	BHARAT_CHECK(HasRoleplayContext(Argument));
}

BHARAT_TEST(WantedRules, PursuitAndRoadblocks)
{
	FPursuitInput Ahead;
	Ahead.TargetX = 100.0;
	const FDriveInputs Straight = ComputePursuitInputs(Ahead);
	BHARAT_CHECK_NEAR(Straight.Steering, 0.0, 1e-9);
	BHARAT_CHECK(Straight.Throttle > 0.9);

	FPursuitInput Left = Ahead;
	Left.TargetX = 0.0;
	Left.TargetY = 100.0;
	BHARAT_CHECK_NEAR(ComputePursuitInputs(Left).Steering, 1.0, 1e-9);

	FPursuitInput TooFast = Ahead;
	TooFast.TargetX = 5.0;
	TooFast.SpeedKmh = 80.0;
	const FDriveInputs Slow = ComputePursuitInputs(TooFast);
	BHARAT_CHECK(Slow.Brake > 0.5);
	BHARAT_CHECK_NEAR(Slow.Throttle, 0.0, 0);

	double X = 0, Y = 0;
	RoadblockPoint(0, 0, 20, 0, 8, 100, X, Y);
	BHARAT_CHECK_NEAR(X, 160, 1e-9);
	RoadblockPoint(0, 0, 5, 0, 8, 100, X, Y);
	BHARAT_CHECK_NEAR(X, 100, 1e-9);
	RoadblockPoint(3, 4, 0, 0, 8, 100, X, Y);
	BHARAT_CHECK_NEAR(X, 3, 0);
	BHARAT_CHECK_NEAR(Y, 4, 0);
}

BHARAT_TEST(Wanted, CanHarmAsksEveryProtection)
{
	FHarmFacts Facts;
	BHARAT_CHECK(CanHarm(Facts));

	// The history policy wins over everything, also for NPC victims and for victims who fight back.
	Facts.bHistoryPolicyAllows = false;
	BHARAT_CHECK(!CanHarm(Facts));
	Facts.bVictimIsPlayer = true;
	Facts.bVictimEngaged = true;
	BHARAT_CHECK(!CanHarm(Facts));

	Facts = FHarmFacts{};
	Facts.bVictimCanBeDamaged = false;
	BHARAT_CHECK(!CanHarm(Facts));

	Facts = FHarmFacts{};
	Facts.bInSafeZone = true;
	BHARAT_CHECK(!CanHarm(Facts));

	Facts = FHarmFacts{};
	Facts.bVictimIsPlayer = true;
	Facts.bVictimNewPlayerProtected = true;
	BHARAT_CHECK(!CanHarm(Facts));
	Facts.bVictimEngaged = true;
	BHARAT_CHECK(CanHarm(Facts));
}
