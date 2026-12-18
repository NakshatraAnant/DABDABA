// Copyright [Working title]. All rights reserved.

#include "Rules/WantedRules.h"

#include <algorithm>

namespace bharat::rules
{
	namespace
	{
		constexpr double Pi = 3.14159265358979323846;

		double WrapDeg(double Deg)
		{
			double Out = std::fmod(Deg + 180.0, 360.0);
			if (Out < 0.0)
			{
				Out += 360.0;
			}
			return Out - 180.0;
		}
	}

	const FFirLevelRule* FindFirLevel(const FFirLevelTable& Table, int Level)
	{
		for (const FFirLevelRule& Rule : Table)
		{
			if (Rule.Level == Level)
			{
				return &Rule;
			}
		}
		return nullptr;
	}

	int ApplyCrime(FWantedState& State, int CrimeLevel, double NowUnix, int MaxLevel, const FEscalationRules& Rules)
	{
		const int Cap = Clamp(MaxLevel, 1, 5);
		if (CrimeLevel <= 0)
		{
			return State.Level;
		}
		int NewLevel = std::max(State.Level, Clamp(CrimeLevel, 1, 5));
		if (CrimeLevel >= 4)
		{
			const double Window = Rules.WindowGameDays * Rules.RealSecondsPerGameDay;
			State.Level4CrimeTimes.push_back(NowUnix);
			State.Level4CrimeTimes.erase(
				std::remove_if(State.Level4CrimeTimes.begin(), State.Level4CrimeTimes.end(), [&](double Time) { return NowUnix - Time > Window; }),
				State.Level4CrimeTimes.end());
			if (Rules.RepeatLevel4CountForLevel5 > 0 && static_cast<int>(State.Level4CrimeTimes.size()) >= Rules.RepeatLevel4CountForLevel5)
			{
				NewLevel = 5;
			}
		}
		State.Level = std::min(NewLevel, Cap);
		State.SecondsOutOfSight = 0.0;
		return State.Level;
	}

	bool TickWantedClearing(FWantedState& State, double DeltaS, bool bSeen, const FFirLevelTable& Table)
	{
		if (State.Level <= 0)
		{
			State.SecondsOutOfSight = 0.0;
			return false;
		}
		if (bSeen)
		{
			State.SecondsOutOfSight = 0.0;
			return false;
		}
		const FFirLevelRule* Rule = FindFirLevel(Table, State.Level);
		if (!Rule || Rule->ClearOutOfSightS < 0.0)
		{
			return false;
		}
		State.SecondsOutOfSight += DeltaS > 0.0 ? DeltaS : 0.0;
		if (State.SecondsOutOfSight >= Rule->ClearOutOfSightS)
		{
			State.Level = 0;
			State.SecondsOutOfSight = 0.0;
			return true;
		}
		return false;
	}

	double ClearingProgress(const FWantedState& State, const FFirLevelTable& Table)
	{
		const FFirLevelRule* Rule = FindFirLevel(Table, State.Level);
		if (!Rule || Rule->ClearOutOfSightS <= 0.0)
		{
			return 0.0;
		}
		return Clamp(State.SecondsOutOfSight / Rule->ClearOutOfSightS, 0.0, 1.0);
	}

	void ResetWanted(FWantedState& State)
	{
		State.Level = 0;
		State.SecondsOutOfSight = 0.0;
		State.Level4CrimeTimes.clear();
	}

	int NpcUnitsToDispatch(const FFirLevelRule& Rule, int OnDutyPlayerPolice, int PlayerPolicePerNpcUnit)
	{
		if (Rule.NpcUnits <= 0)
		{
			return 0;
		}
		const int Replaced = PlayerPolicePerNpcUnit > 0 ? std::max(0, OnDutyPlayerPolice) / PlayerPolicePerNpcUnit : 0;
		return std::max(1, Rule.NpcUnits - Replaced);
	}

	bool NpcYieldsArrest(bool bPlayerOfficerWithinRange)
	{
		return bPlayerOfficerWithinRange;
	}

	std::string BailItemForLevel(const FFirLevelTable& Table, int Level)
	{
		const FFirLevelRule* Rule = FindFirLevel(Table, Level);
		return Rule ? Rule->BailItem : std::string();
	}

	int JailMinutesForLevel(const FFirLevelTable& Table, int Level)
	{
		const FFirLevelRule* Rule = FindFirLevel(Table, Level);
		return Rule ? Rule->JailMinutes : 0;
	}

	double JailSecondsRemaining(double SentenceStartUnix, int JailMinutes, double NowUnix, int SkippedMinutes)
	{
		const int Skipped = Clamp(SkippedMinutes, 0, 1);
		const double End = SentenceStartUnix + 60.0 * static_cast<double>(std::max(0, JailMinutes - Skipped));
		return End > NowUnix ? End - NowUnix : 0.0;
	}

	bool IsProtectedFromAttack(bool bVictimNewPlayerProtected, bool bVictimEngaged)
	{
		return bVictimNewPlayerProtected && !bVictimEngaged;
	}

	bool CanHarm(const FHarmFacts& Facts)
	{
		if (!Facts.bHistoryPolicyAllows || !Facts.bVictimCanBeDamaged || Facts.bInSafeZone)
		{
			return false;
		}
		return !Facts.bVictimIsPlayer || !IsProtectedFromAttack(Facts.bVictimNewPlayerProtected, Facts.bVictimEngaged);
	}

	bool HasRoleplayContext(const FKillContext& Context)
	{
		return Context.bVictimAttackedKiller || Context.bVictimHadWeaponDrawn || Context.bLawfulPoliceForce || Context.bTurfWar
			|| Context.bSharedCrimeScene || Context.bRecentInteraction;
	}

	FDriveInputs ComputePursuitInputs(const FPursuitInput& Input)
	{
		FDriveInputs Out;
		const double Dx = Input.TargetX - Input.X;
		const double Dy = Input.TargetY - Input.Y;
		const double Distance = std::sqrt(Dx * Dx + Dy * Dy);
		if (Distance <= 0.01)
		{
			Out.Brake = 1.0;
			return Out;
		}
		const double DesiredYaw = std::atan2(Dy, Dx) * 180.0 / Pi;
		const double Error = WrapDeg(DesiredYaw - Input.HeadingYawDeg);
		const double FullLock = Input.FullLockDeg > 1.0 ? Input.FullLockDeg : 1.0;
		Out.Steering = Clamp(Error / FullLock, -1.0, 1.0);

		double DesiredSpeed = Input.MaxSpeedKmh;
		if (Input.FollowDistanceM > 0.0 && Distance < Input.FollowDistanceM)
		{
			DesiredSpeed *= Distance / Input.FollowDistanceM;
		}
		// Slow down for sharp turns, as a driver would; a target behind us means a hard turn at low speed.
		DesiredSpeed *= 1.0 - 0.6 * std::fabs(Out.Steering);
		const double SpeedError = DesiredSpeed - Input.SpeedKmh;
		if (SpeedError >= 0.0)
		{
			Out.Throttle = Clamp(SpeedError / 20.0, 0.0, 1.0);
		}
		else
		{
			Out.Brake = Clamp(-SpeedError / 20.0, 0.0, 1.0);
		}
		return Out;
	}

	void RoadblockPoint(double X, double Y, double VelX, double VelY, double LeadSeconds, double MinAheadM, double& OutX, double& OutY)
	{
		const double Speed = std::sqrt(VelX * VelX + VelY * VelY);
		if (Speed < 0.1)
		{
			OutX = X;
			OutY = Y;
			return;
		}
		const double Ahead = std::max(MinAheadM, Speed * LeadSeconds);
		OutX = X + VelX / Speed * Ahead;
		OutY = Y + VelY / Speed * Ahead;
	}
}
