// Copyright [Working title]. All rights reserved.
//
// FIR levels, clearing, escalation, police response sizing, bail and jail, new-player protection and the random
// killing rule (docs/01_Game_design.md "Factions, crime, police and wanted system", wanted.json, DECISIONS.md D-024).

#pragma once

#include "Rules/RulesCommon.h"

#include <string>
#include <vector>

namespace bharat::rules
{
	/** One wanted.json "levels" row. */
	struct FFirLevelRule
	{
		int Level = 0;
		/** Real seconds out of sight of police and cameras to clear; negative means it never clears (level 5). */
		double ClearOutOfSightS = -1.0;
		int NpcUnits = 0;
		bool bNotifyPlayerPolice = false;
		bool bRoadblocks = false;
		/** Minimum police rank of the special unit; 0 when there is none. */
		int SpecialUnitMinRank = 0;
		bool bServerWideAlert = false;
		std::string BailItem;
		int JailMinutes = 0;
	};

	using FFirLevelTable = std::vector<FFirLevelRule>;

	const FFirLevelRule* FindFirLevel(const FFirLevelTable& Table, int Level);

	struct FEscalationRules
	{
		int RepeatLevel4CountForLevel5 = 2;
		double WindowGameDays = 1.0;
		double RealSecondsPerGameDay = 14400.0;
	};

	struct FWantedState
	{
		int Level = 0;
		double SecondsOutOfSight = 0.0;
		/** Unix seconds of recent level-4 crimes, for escalation to level 5. */
		std::vector<double> Level4CrimeTimes;
	};

	/**
	 * Applies a crime: the level becomes the higher of the current level and the crime's level. Committing level-4
	 * crimes RepeatLevel4CountForLevel5 times within the window escalates to 5. The result never exceeds MaxLevel
	 * (law.max_fir_level, 4 in version 1). Any new crime restarts the out-of-sight clock. Returns the new level.
	 */
	int ApplyCrime(FWantedState& State, int CrimeLevel, double NowUnix, int MaxLevel, const FEscalationRules& Rules);

	/**
	 * Advances the clearing clock. Seen by police or a camera resets it; out of sight it counts up and clears the
	 * level when it reaches the level's clear time. Returns true on the tick the level clears.
	 */
	bool TickWantedClearing(FWantedState& State, double DeltaS, bool bSeen, const FFirLevelTable& Table);

	/** Fraction 0..1 of the way to clearing, for the HUD. 0 when the level cannot clear. */
	double ClearingProgress(const FWantedState& State, const FFirLevelTable& Table);

	/** Clears the state after an arrest or death. */
	void ResetWanted(FWantedState& State);

	/**
	 * NPC police units to send for a level. NPCs back-fill: each PlayerPolicePerNpcUnit on-duty player officers replace
	 * one NPC unit, but levels that send NPCs always get at least one so crime stays risky.
	 */
	int NpcUnitsToDispatch(const FFirLevelRule& Rule, int OnDutyPlayerPolice, int PlayerPolicePerNpcUnit);

	/**
	 * Player police always outrank NPCs: an NPC unit hands an arrest over when a player officer is close enough to
	 * make it, and never takes command of a scene a player officer leads.
	 */
	bool NpcYieldsArrest(bool bPlayerOfficerWithinRange);

	/** Bail item and jail minutes for a level, with level 5 (no bail) returning an empty item. */
	std::string BailItemForLevel(const FFirLevelTable& Table, int Level);
	int JailMinutesForLevel(const FFirLevelTable& Table, int Level);

	/** Real seconds of jail left. One minute can be skipped per sentence with a rewarded ad (D-034). */
	double JailSecondsRemaining(double SentenceStartUnix, int JailMinutes, double NowUnix, int SkippedMinutes);

	// ---------------------------------------------------------------- Protection and random killing

	/**
	 * New-player protection (first 3 hours): a protected player cannot be hurt, robbed or mugged by other players
	 * unless they chose to take part, which means they attacked someone or committed a crime themselves.
	 */
	bool IsProtectedFromAttack(bool bVictimNewPlayerProtected, bool bVictimEngaged);

	/** Everything that decides whether one character may hurt another. */
	struct FHarmFacts
	{
		/** The history damage policy (docs/05): civilians, places of worship and sacred figures are never harmed. */
		bool bHistoryPolicyAllows = true;
		/** AActor::CanBeDamaged: systems switch it off for actors that must never take damage. */
		bool bVictimCanBeDamaged = true;
		bool bInSafeZone = false;
		bool bVictimIsPlayer = false;
		bool bVictimNewPlayerProtected = false;
		bool bVictimEngaged = false;
	};

	/** The single damage gate for shots, melee, explosions, fire and vehicle hits. */
	bool CanHarm(const FHarmFacts& Facts);

	/** What the server knows about a kill when deciding if it had a roleplay reason. */
	struct FKillContext
	{
		/** The victim hurt the killer, or aimed or fired at them, within the context window. */
		bool bVictimAttackedKiller = false;
		/** The victim had a weapon drawn near the killer. */
		bool bVictimHadWeaponDrawn = false;
		/** The killer is an on-duty officer and the victim was wanted at FIR 2 or more. */
		bool bLawfulPoliceForce = false;
		/** Killer and victim belong to rival gangs during a scheduled turf war window. */
		bool bTurfWar = false;
		/** They were in the same robbery, heist or chase scene (one was wanted and the other police, or crew vs. guard). */
		bool bSharedCrimeScene = false;
		/** They talked (voice, text or emote) within the context window: an argument that escalated. */
		bool bRecentInteraction = false;
	};

	bool HasRoleplayContext(const FKillContext& Context);
}

namespace bharat::rules
{
	// ---------------------------------------------------------------- Police response helpers

	struct FPursuitInput
	{
		/** Vehicle heading and position in the plane (metres). */
		double HeadingYawDeg = 0.0;
		double X = 0.0;
		double Y = 0.0;
		double TargetX = 0.0;
		double TargetY = 0.0;
		double SpeedKmh = 0.0;
		double MaxSpeedKmh = 80.0;
		/** Distance at which the pursuer slows to match the target instead of ramming it. */
		double FollowDistanceM = 12.0;
		/** Steering angle that maps to full lock. */
		double FullLockDeg = 35.0;
	};

	struct FDriveInputs
	{
		double Throttle = 0.0;
		double Steering = 0.0;
		double Brake = 0.0;
	};

	/** Pure-pursuit steering toward a target point for NPC police vehicles. */
	FDriveInputs ComputePursuitInputs(const FPursuitInput& Input);

	/** Where to put a roadblock: LeadSeconds ahead of the suspect along its velocity, at least MinAheadM away. */
	void RoadblockPoint(double X, double Y, double VelX, double VelY, double LeadSeconds, double MinAheadM, double& OutX, double& OutY);
}
