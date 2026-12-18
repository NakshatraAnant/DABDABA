// Copyright [Working title]. All rights reserved.

#include "Rules/HeistRules.h"

namespace bharat::rules
{
	const char* HeistStartReason(EHeistStartCheck Check)
	{
		switch (Check)
		{
		case EHeistStartCheck::Ok: return "ok";
		case EHeistStartCheck::AlreadyRunning: return "already_running";
		case EHeistStartCheck::CrewTooSmall: return "crew_too_small";
		case EHeistStartCheck::CrewTooLarge: return "crew_too_large";
		case EHeistStartCheck::CrewLevelTooLow: return "crew_level_too_low";
		case EHeistStartCheck::NotEnoughPolice: return "not_enough_police";
		case EHeistStartCheck::OnCooldown: return "cooldown";
		case EHeistStartCheck::NoStages: return "no_stages";
		}
		return "unknown";
	}

	double HeistCooldownRemainingS(const FHeistRules& Rules, double LastCompletedUnix, double NowUnix)
	{
		if (LastCompletedUnix <= 0.0)
		{
			return 0.0;
		}
		const double End = LastCompletedUnix + Rules.CooldownGameDays * Rules.RealSecondsPerGameDay;
		return End > NowUnix ? End - NowUnix : 0.0;
	}

	EHeistStartCheck CanStartHeist(const FHeistRules& Rules, const std::vector<int>& CrewLevels, int OnDutyPolice, double LastCompletedUnix,
		double NowUnix, bool bAlreadyRunning)
	{
		if (Rules.Stages.empty())
		{
			return EHeistStartCheck::NoStages;
		}
		if (bAlreadyRunning)
		{
			return EHeistStartCheck::AlreadyRunning;
		}
		const int Crew = static_cast<int>(CrewLevels.size());
		if (Crew < Rules.CrewMin)
		{
			return EHeistStartCheck::CrewTooSmall;
		}
		if (Crew > Rules.CrewMax)
		{
			return EHeistStartCheck::CrewTooLarge;
		}
		for (int Level : CrewLevels)
		{
			if (Level < Rules.MinCrewLevel)
			{
				return EHeistStartCheck::CrewLevelTooLow;
			}
		}
		if (OnDutyPolice < Rules.MinPoliceOnline)
		{
			return EHeistStartCheck::NotEnoughPolice;
		}
		if (HeistCooldownRemainingS(Rules, LastCompletedUnix, NowUnix) > 0.0)
		{
			return EHeistStartCheck::OnCooldown;
		}
		return EHeistStartCheck::Ok;
	}

	std::string CurrentHeistStage(const FHeistRules& Rules, const FHeistRun& Run)
	{
		if (Run.Status != EHeistStatus::Running || Run.StageIndex < 0 || Run.StageIndex >= static_cast<int>(Rules.Stages.size()))
		{
			return std::string();
		}
		return Rules.Stages[static_cast<std::size_t>(Run.StageIndex)];
	}

	bool StageAlertsPolice(const FHeistRules& Rules, int StageIndex)
	{
		return StageIndex >= 0 && StageIndex < static_cast<int>(Rules.Stages.size()) && Rules.Stages[static_cast<std::size_t>(StageIndex)] == Rules.PoliceAlertStage;
	}

	EHeistAdvance AdvanceHeist(FHeistRun& Run, const FHeistRules& Rules, const std::string& CompletedStage)
	{
		if (Run.Status != EHeistStatus::Running)
		{
			return EHeistAdvance::NotRunning;
		}
		if (CurrentHeistStage(Rules, Run) != CompletedStage)
		{
			return EHeistAdvance::WrongStage;
		}
		++Run.StageIndex;
		if (Run.StageIndex >= static_cast<int>(Rules.Stages.size()))
		{
			Run.Status = EHeistStatus::Completed;
			return EHeistAdvance::Completed;
		}
		if (StageAlertsPolice(Rules, Run.StageIndex))
		{
			Run.bPoliceAlerted = true;
		}
		return EHeistAdvance::Advanced;
	}

	void FailHeist(FHeistRun& Run)
	{
		if (Run.Status == EHeistStatus::Running)
		{
			Run.Status = EHeistStatus::Failed;
		}
	}

	bool HeistCanContinue(int ActiveCrew)
	{
		return ActiveCrew > 0;
	}

	const char* RobberyReason(ERobberyCheck Check)
	{
		switch (Check)
		{
		case ERobberyCheck::Ok: return "ok";
		case ERobberyCheck::NotRobbable: return "not_robbable";
		case ERobberyCheck::InSafeZone: return "safe_zone";
		case ERobberyCheck::NotArmed: return "not_armed";
		case ERobberyCheck::AlreadyBeingRobbed: return "in_progress";
		case ERobberyCheck::OnCooldown: return "cooldown";
		}
		return "unknown";
	}

	ERobberyCheck CheckShopRobbery(const FRobberyFacts& Facts)
	{
		if (!Facts.bShopRobbable)
		{
			return ERobberyCheck::NotRobbable;
		}
		if (Facts.bInSafeZone)
		{
			return ERobberyCheck::InSafeZone;
		}
		if (!Facts.bRobberHasFirearmDrawn)
		{
			return ERobberyCheck::NotArmed;
		}
		if (Facts.bInProgress)
		{
			return ERobberyCheck::AlreadyBeingRobbed;
		}
		if (Facts.LastRobbedUnix > 0.0 && Facts.NowUnix - Facts.LastRobbedUnix < Facts.CooldownS)
		{
			return ERobberyCheck::OnCooldown;
		}
		return ERobberyCheck::Ok;
	}
}
