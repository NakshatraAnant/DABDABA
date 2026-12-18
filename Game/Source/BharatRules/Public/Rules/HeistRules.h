// Copyright [Working title]. All rights reserved.
//
// Shop robberies and heists (docs/01_Game_design.md "Heists", shops.json "heists"). The stage machine runs on the
// dedicated server; Nakama pays out loot through srv_robbery_payout and enforces cooldowns again.

#pragma once

#include "Rules/RulesCommon.h"

#include <string>
#include <vector>

namespace bharat::rules
{
	struct FHeistRules
	{
		std::vector<std::string> Stages;
		std::string PoliceAlertStage;
		int CrewMin = 3;
		int CrewMax = 6;
		int MinPoliceOnline = 4;
		int MinCrewLevel = 10;
		double CooldownGameDays = 3.0;
		double RealSecondsPerGameDay = 14400.0;
	};

	enum class EHeistStartCheck : int
	{
		Ok,
		AlreadyRunning,
		CrewTooSmall,
		CrewTooLarge,
		CrewLevelTooLow,
		NotEnoughPolice,
		OnCooldown,
		NoStages
	};

	const char* HeistStartReason(EHeistStartCheck Check);

	/** LastCompletedUnix <= 0 means the heist was never done on this server. */
	EHeistStartCheck CanStartHeist(const FHeistRules& Rules, const std::vector<int>& CrewLevels, int OnDutyPolice, double LastCompletedUnix,
		double NowUnix, bool bAlreadyRunning);

	double HeistCooldownRemainingS(const FHeistRules& Rules, double LastCompletedUnix, double NowUnix);

	enum class EHeistStatus : int
	{
		Running,
		Completed,
		Failed
	};

	struct FHeistRun
	{
		/** Index into Rules.Stages of the stage the crew is working on. */
		int StageIndex = 0;
		bool bPoliceAlerted = false;
		EHeistStatus Status = EHeistStatus::Running;
	};

	enum class EHeistAdvance : int
	{
		Advanced,
		/** The last stage finished: the heist is complete and loot can be paid. */
		Completed,
		WrongStage,
		NotRunning
	};

	/** Current stage name or an empty string when the run is over. */
	std::string CurrentHeistStage(const FHeistRules& Rules, const FHeistRun& Run);

	/**
	 * Marks CompletedStage done. Stages must finish in order. The police are alerted when the crew reaches the alert
	 * stage (the vault for the jeweller), before they start it.
	 */
	EHeistAdvance AdvanceHeist(FHeistRun& Run, const FHeistRules& Rules, const std::string& CompletedStage);

	/** True when entering this stage index alerts the police. */
	bool StageAlertsPolice(const FHeistRules& Rules, int StageIndex);

	/** The crew failed: everyone arrested or downed, or the getaway timed out. */
	void FailHeist(FHeistRun& Run);

	/** The run continues while at least one crew member is free and conscious. */
	bool HeistCanContinue(int ActiveCrew);

	// ---------------------------------------------------------------- Shop robbery

	enum class ERobberyCheck : int
	{
		Ok,
		NotRobbable,
		InSafeZone,
		NotArmed,
		AlreadyBeingRobbed,
		OnCooldown
	};

	const char* RobberyReason(ERobberyCheck Check);

	struct FRobberyFacts
	{
		bool bShopRobbable = false;
		bool bInSafeZone = false;
		bool bRobberHasFirearmDrawn = false;
		bool bInProgress = false;
		double LastRobbedUnix = 0.0;
		double NowUnix = 0.0;
		double CooldownS = 0.0;
	};

	ERobberyCheck CheckShopRobbery(const FRobberyFacts& Facts);
}
