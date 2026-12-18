// Copyright [Working title]. All rights reserved.
//
// City level 1-100, six skills with small capped perks and the Civic / Street reputation axes
// (docs/01_Game_design.md, "Progression"). Numbers come from data/tables/economy.json "progression"; the XP curve is
// written there as a formula string, which ParseXpCurve reads so the curve lives in exactly one place.

#pragma once

#include "Rules/RulesCommon.h"

#include <array>
#include <string>

namespace bharat::rules
{
	/** xp_to_next = Base + Linear * (level - 1) ^ Exponent, rounded down. */
	struct FXpCurve
	{
		double Base = 250.0;
		double Linear = 50.0;
		double Exponent = 1.35;
		int MaxLevel = 100;
	};

	/**
	 * Reads "xp_to_next = 250 + 50 * (level - 1) ^ 1.35, rounded down" (spaces optional, text after the exponent
	 * ignored). Returns false and leaves Out unchanged if the formula has a different shape.
	 */
	bool ParseXpCurve(const std::string& Formula, FXpCurve& Out);

	/** XP needed to go from Level to Level + 1. Zero at or above the maximum level. */
	std::int64_t XpToNext(int Level, const FXpCurve& Curve);

	/** Total XP from a fresh level-1 character to the start of Level. */
	std::int64_t TotalXpForLevel(int Level, const FXpCurve& Curve);

	struct FLevelState
	{
		int Level = 1;
		/** XP earned inside the current level. */
		std::int64_t XpIntoLevel = 0;
	};

	/** Level reached with a total amount of XP. */
	FLevelState LevelFromTotalXp(std::int64_t TotalXp, const FXpCurve& Curve);

	/**
	 * Adds XP with a bonus percent (VIP), capped at MaxBonusPercent (Game design: no multiplier above +10%).
	 * Negative amounts are ignored. Returns the number of levels gained. At the max level XP stops accumulating.
	 */
	int AddXp(FLevelState& State, std::int64_t Amount, double BonusPercent, double MaxBonusPercent, const FXpCurve& Curve);

	/** The bonus actually granted for an amount: floor(Amount * min(Bonus, Max) / 100). */
	std::int64_t XpBonus(std::int64_t Amount, double BonusPercent, double MaxBonusPercent);

	enum class ESkill : int
	{
		Driving,
		Shooting,
		Fitness,
		Mechanics,
		Charisma,
		Business,
		Count
	};

	constexpr int SkillCount = static_cast<int>(ESkill::Count);

	/** Skill names exactly as economy.json "skills" spells them; returns false for an unknown name. */
	bool SkillFromName(const std::string& Name, ESkill& Out);
	const char* SkillName(ESkill Skill);

	struct FSkillConfig
	{
		double SkillMax = 100.0;
		/** The strongest perk any skill can give, in percent (economy.json skill_perk_cap_percent). */
		double PerkCapPercent = 10.0;
		/** Skill points per XP earned with that skill (economy.json skill_gain_per_xp). */
		double GainPerXp = 0.02;
		/** How much slower the last point is than the first: gain *= 1 - Diminish * value / max. */
		double Diminish = 0.75;
	};

	/** Skill after earning Xp with it: grows by use, slower near the top, never above SkillMax. */
	double GainSkill(double Current, double Xp, const FSkillConfig& Config);

	/** Perk strength in percent: linear in skill and capped (Fitness +stamina, Driving +grip assist, ...). */
	double PerkPercent(double Skill, const FSkillConfig& Config);

	struct FReputationConfig
	{
		int Min = -100;
		int Max = 100;
	};

	/** Adds Delta and clamps to the axis range. Overflow-safe for any int inputs. */
	int ApplyReputation(int Current, int Delta, const FReputationConfig& Config);

	/** New-player protection ("New in town") lasts for the first ProtectionMinutes of play. */
	bool IsNewPlayerProtected(std::int64_t PlaytimeSeconds, int ProtectionMinutes);

	/** Level gates from economy.json "gates" (weapon licence 5, room 10, property 20, business 30). */
	inline bool MeetsLevelGate(int Level, int GateLevel) { return Level >= GateLevel; }
}
