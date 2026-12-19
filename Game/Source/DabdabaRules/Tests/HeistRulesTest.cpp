// Copyright DABDABA. All rights reserved.
//
// The jeweller heist mirrors data/tables/shops.json "heists".

#include "DabdabaTest.h"
#include "Rules/HeistRules.h"

using namespace dabdaba::rules;

namespace
{
	FHeistRules Jeweller()
	{
		FHeistRules Rules;
		Rules.Stages = {"scout", "gear", "entry", "vault", "getaway"};
		Rules.PoliceAlertStage = "vault";
		Rules.CrewMin = 3;
		Rules.CrewMax = 6;
		Rules.MinPoliceOnline = 4;
		Rules.MinCrewLevel = 10;
		Rules.CooldownGameDays = 3;
		return Rules;
	}
	constexpr double Day = 14400.0;
}

DABDABA_TEST(HeistRules, StartConditions)
{
	const FHeistRules Rules = Jeweller();
	DABDABA_CHECK(CanStartHeist(Rules, {10, 12, 15}, 4, 0, 1000, false) == EHeistStartCheck::Ok);
	DABDABA_CHECK(CanStartHeist(Rules, {10, 12}, 4, 0, 1000, false) == EHeistStartCheck::CrewTooSmall);
	DABDABA_CHECK(CanStartHeist(Rules, {10, 10, 10, 10, 10, 10, 10}, 4, 0, 1000, false) == EHeistStartCheck::CrewTooLarge);
	DABDABA_CHECK(CanStartHeist(Rules, {10, 9, 15}, 4, 0, 1000, false) == EHeistStartCheck::CrewLevelTooLow);
	DABDABA_CHECK(CanStartHeist(Rules, {10, 12, 15}, 3, 0, 1000, false) == EHeistStartCheck::NotEnoughPolice);
	DABDABA_CHECK(CanStartHeist(Rules, {10, 12, 15}, 4, 0, 1000, true) == EHeistStartCheck::AlreadyRunning);
	// Server-wide cooldown of three game days.
	DABDABA_CHECK(CanStartHeist(Rules, {10, 12, 15}, 4, 1000, 1000 + 3 * Day - 1, false) == EHeistStartCheck::OnCooldown);
	DABDABA_CHECK(CanStartHeist(Rules, {10, 12, 15}, 4, 1000, 1000 + 3 * Day, false) == EHeistStartCheck::Ok);
	DABDABA_CHECK_NEAR(HeistCooldownRemainingS(Rules, 1000, 1000 + Day), 2 * Day, 1e-9);
	FHeistRules Empty;
	DABDABA_CHECK(CanStartHeist(Empty, {10, 10, 10}, 9, 0, 0, false) == EHeistStartCheck::NoStages);
}

DABDABA_TEST(HeistRules, StageMachine)
{
	const FHeistRules Rules = Jeweller();
	FHeistRun Run;
	DABDABA_CHECK_EQ(CurrentHeistStage(Rules, Run), std::string("scout"));
	DABDABA_CHECK(AdvanceHeist(Run, Rules, "entry") == EHeistAdvance::WrongStage);
	DABDABA_CHECK(AdvanceHeist(Run, Rules, "scout") == EHeistAdvance::Advanced);
	DABDABA_CHECK(AdvanceHeist(Run, Rules, "gear") == EHeistAdvance::Advanced);
	DABDABA_CHECK(!Run.bPoliceAlerted);
	// Finishing the entry puts the crew at the vault: the police are alerted.
	DABDABA_CHECK(AdvanceHeist(Run, Rules, "entry") == EHeistAdvance::Advanced);
	DABDABA_CHECK(Run.bPoliceAlerted);
	DABDABA_CHECK_EQ(CurrentHeistStage(Rules, Run), std::string("vault"));
	DABDABA_CHECK(AdvanceHeist(Run, Rules, "vault") == EHeistAdvance::Advanced);
	DABDABA_CHECK(AdvanceHeist(Run, Rules, "getaway") == EHeistAdvance::Completed);
	DABDABA_CHECK(Run.Status == EHeistStatus::Completed);
	DABDABA_CHECK(AdvanceHeist(Run, Rules, "getaway") == EHeistAdvance::NotRunning);
	DABDABA_CHECK(CurrentHeistStage(Rules, Run).empty());

	FHeistRun Failed;
	AdvanceHeist(Failed, Rules, "scout");
	FailHeist(Failed);
	DABDABA_CHECK(Failed.Status == EHeistStatus::Failed);
	DABDABA_CHECK(AdvanceHeist(Failed, Rules, "gear") == EHeistAdvance::NotRunning);
	DABDABA_CHECK(StageAlertsPolice(Rules, 3));
	DABDABA_CHECK(!StageAlertsPolice(Rules, 2));
	DABDABA_CHECK(HeistCanContinue(1));
	DABDABA_CHECK(!HeistCanContinue(0));
}

DABDABA_TEST(HeistRules, ShopRobbery)
{
	FRobberyFacts Facts;
	DABDABA_CHECK(CheckShopRobbery(Facts) == ERobberyCheck::NotRobbable);
	Facts.bShopRobbable = true;
	Facts.bInSafeZone = true;
	DABDABA_CHECK(CheckShopRobbery(Facts) == ERobberyCheck::InSafeZone);
	Facts.bInSafeZone = false;
	DABDABA_CHECK(CheckShopRobbery(Facts) == ERobberyCheck::NotArmed);
	Facts.bRobberHasFirearmDrawn = true;
	DABDABA_CHECK(CheckShopRobbery(Facts) == ERobberyCheck::Ok);
	Facts.bInProgress = true;
	DABDABA_CHECK(CheckShopRobbery(Facts) == ERobberyCheck::AlreadyBeingRobbed);
	Facts.bInProgress = false;
	Facts.LastRobbedUnix = 1000;
	Facts.NowUnix = 1500;
	Facts.CooldownS = 600;
	DABDABA_CHECK(CheckShopRobbery(Facts) == ERobberyCheck::OnCooldown);
	Facts.NowUnix = 1600;
	DABDABA_CHECK(CheckShopRobbery(Facts) == ERobberyCheck::Ok);
	DABDABA_CHECK_EQ(std::string(RobberyReason(ERobberyCheck::InSafeZone)), std::string("safe_zone"));
}
