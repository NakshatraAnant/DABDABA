// Copyright [Working title]. All rights reserved.
//
// The jeweller heist mirrors data/tables/shops.json "heists".

#include "BharatTest.h"
#include "Rules/HeistRules.h"

using namespace bharat::rules;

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

BHARAT_TEST(HeistRules, StartConditions)
{
	const FHeistRules Rules = Jeweller();
	BHARAT_CHECK(CanStartHeist(Rules, {10, 12, 15}, 4, 0, 1000, false) == EHeistStartCheck::Ok);
	BHARAT_CHECK(CanStartHeist(Rules, {10, 12}, 4, 0, 1000, false) == EHeistStartCheck::CrewTooSmall);
	BHARAT_CHECK(CanStartHeist(Rules, {10, 10, 10, 10, 10, 10, 10}, 4, 0, 1000, false) == EHeistStartCheck::CrewTooLarge);
	BHARAT_CHECK(CanStartHeist(Rules, {10, 9, 15}, 4, 0, 1000, false) == EHeistStartCheck::CrewLevelTooLow);
	BHARAT_CHECK(CanStartHeist(Rules, {10, 12, 15}, 3, 0, 1000, false) == EHeistStartCheck::NotEnoughPolice);
	BHARAT_CHECK(CanStartHeist(Rules, {10, 12, 15}, 4, 0, 1000, true) == EHeistStartCheck::AlreadyRunning);
	// Server-wide cooldown of three game days.
	BHARAT_CHECK(CanStartHeist(Rules, {10, 12, 15}, 4, 1000, 1000 + 3 * Day - 1, false) == EHeistStartCheck::OnCooldown);
	BHARAT_CHECK(CanStartHeist(Rules, {10, 12, 15}, 4, 1000, 1000 + 3 * Day, false) == EHeistStartCheck::Ok);
	BHARAT_CHECK_NEAR(HeistCooldownRemainingS(Rules, 1000, 1000 + Day), 2 * Day, 1e-9);
	FHeistRules Empty;
	BHARAT_CHECK(CanStartHeist(Empty, {10, 10, 10}, 9, 0, 0, false) == EHeistStartCheck::NoStages);
}

BHARAT_TEST(HeistRules, StageMachine)
{
	const FHeistRules Rules = Jeweller();
	FHeistRun Run;
	BHARAT_CHECK_EQ(CurrentHeistStage(Rules, Run), std::string("scout"));
	BHARAT_CHECK(AdvanceHeist(Run, Rules, "entry") == EHeistAdvance::WrongStage);
	BHARAT_CHECK(AdvanceHeist(Run, Rules, "scout") == EHeistAdvance::Advanced);
	BHARAT_CHECK(AdvanceHeist(Run, Rules, "gear") == EHeistAdvance::Advanced);
	BHARAT_CHECK(!Run.bPoliceAlerted);
	// Finishing the entry puts the crew at the vault: the police are alerted.
	BHARAT_CHECK(AdvanceHeist(Run, Rules, "entry") == EHeistAdvance::Advanced);
	BHARAT_CHECK(Run.bPoliceAlerted);
	BHARAT_CHECK_EQ(CurrentHeistStage(Rules, Run), std::string("vault"));
	BHARAT_CHECK(AdvanceHeist(Run, Rules, "vault") == EHeistAdvance::Advanced);
	BHARAT_CHECK(AdvanceHeist(Run, Rules, "getaway") == EHeistAdvance::Completed);
	BHARAT_CHECK(Run.Status == EHeistStatus::Completed);
	BHARAT_CHECK(AdvanceHeist(Run, Rules, "getaway") == EHeistAdvance::NotRunning);
	BHARAT_CHECK(CurrentHeistStage(Rules, Run).empty());

	FHeistRun Failed;
	AdvanceHeist(Failed, Rules, "scout");
	FailHeist(Failed);
	BHARAT_CHECK(Failed.Status == EHeistStatus::Failed);
	BHARAT_CHECK(AdvanceHeist(Failed, Rules, "gear") == EHeistAdvance::NotRunning);
	BHARAT_CHECK(StageAlertsPolice(Rules, 3));
	BHARAT_CHECK(!StageAlertsPolice(Rules, 2));
	BHARAT_CHECK(HeistCanContinue(1));
	BHARAT_CHECK(!HeistCanContinue(0));
}

BHARAT_TEST(HeistRules, ShopRobbery)
{
	FRobberyFacts Facts;
	BHARAT_CHECK(CheckShopRobbery(Facts) == ERobberyCheck::NotRobbable);
	Facts.bShopRobbable = true;
	Facts.bInSafeZone = true;
	BHARAT_CHECK(CheckShopRobbery(Facts) == ERobberyCheck::InSafeZone);
	Facts.bInSafeZone = false;
	BHARAT_CHECK(CheckShopRobbery(Facts) == ERobberyCheck::NotArmed);
	Facts.bRobberHasFirearmDrawn = true;
	BHARAT_CHECK(CheckShopRobbery(Facts) == ERobberyCheck::Ok);
	Facts.bInProgress = true;
	BHARAT_CHECK(CheckShopRobbery(Facts) == ERobberyCheck::AlreadyBeingRobbed);
	Facts.bInProgress = false;
	Facts.LastRobbedUnix = 1000;
	Facts.NowUnix = 1500;
	Facts.CooldownS = 600;
	BHARAT_CHECK(CheckShopRobbery(Facts) == ERobberyCheck::OnCooldown);
	Facts.NowUnix = 1600;
	BHARAT_CHECK(CheckShopRobbery(Facts) == ERobberyCheck::Ok);
	BHARAT_CHECK_EQ(std::string(RobberyReason(ERobberyCheck::InSafeZone)), std::string("safe_zone"));
}
