// Copyright [Working title]. All rights reserved.
//
// Body needs: hunger, thirst, energy and hygiene (docs/01_Game_design.md, "Body needs"). Engine-free so the same
// drain and effect rules run in native tests and in UBharatNeedsComponent on the dedicated server. All tunable numbers
// come from data/tables/needs.json; the defaults below mirror that file so tests document the design table.

#pragma once

#include "Rules/RulesCommon.h"

#include <array>

namespace bharat::rules
{
	enum class ENeed : int
	{
		Hunger,
		Thirst,
		Energy,
		Hygiene,
		Count
	};

	constexpr int NeedCount = static_cast<int>(ENeed::Count);

	/** Need values run from 0 (empty) to 100 (fully satisfied). */
	constexpr double NeedMax = 100.0;

	/** What a need does to the body once it falls below a threshold. Neutral values mean "no effect". */
	struct FNeedEffectLevel
	{
		/** Multiplies maximum stamina (1 = unchanged). */
		double StaminaMaxMultiplier = 1.0;
		/** Multiplies stamina regeneration (1 = unchanged). */
		double StaminaRegenMultiplier = 1.0;
		/** Blur at the edges of the screen, 0..1 (thirst). */
		double EdgeBlur = 0.0;
		/** Extra reaction delay in seconds (energy): slower acceleration and steering response. */
		double ReactionDelaySeconds = 0.0;
		/** Full-screen blur while driving, 0..1 (energy at the extreme). */
		double DrivingBlur = 0.0;
		/** NPCs react (step away, comment) to the player (hygiene). */
		bool bNpcReacts = false;
		/** Some jobs refuse to start a shift (hygiene). */
		bool bJobRefusal = false;
	};

	struct FNeedConfig
	{
		/** Real seconds for the need to drain from 100 to 0 while awake and at rest. */
		double DrainRealSeconds = 7200.0;
		/** Drain multiplier in summer heat (thirst drains faster: Game design table). */
		double HeatDrainMultiplier = 1.0;
		/** Drain multiplier while sprinting or doing hard work. */
		double ExertionDrainMultiplier = 1.0;
		/** Drain multiplier while asleep. Ignored when SleepRestoreRealSeconds > 0. */
		double SleepDrainMultiplier = 1.0;
		/** When > 0, sleeping restores the need from 0 to 100 in this many real seconds (energy). */
		double SleepRestoreRealSeconds = 0.0;
		/** Below this value the Low effects apply. */
		double LowThreshold = 30.0;
		/** Below this value the Critical effects apply instead. */
		double CriticalThreshold = 10.0;
		FNeedEffectLevel Low;
		FNeedEffectLevel Critical;
		/** Health lost per real minute while the need sits at 0 (hunger: "then slow health loss"). */
		double HealthLossPerMinuteAtZero = 0.0;
	};

	struct FNeedsConfig
	{
		std::array<FNeedConfig, NeedCount> Needs{};
	};

	/** The design table as written in needs.json. Used by tests and as the documented reference. */
	FNeedsConfig MakeDefaultNeedsConfig();

	struct FNeedsState
	{
		std::array<double, NeedCount> Values{NeedMax, NeedMax, NeedMax, NeedMax};

		double Get(ENeed Need) const { return Values[static_cast<std::size_t>(Need)]; }
		void Set(ENeed Need, double Value) { Values[static_cast<std::size_t>(Need)] = Clamp(Value, 0.0, NeedMax); }
	};

	/** What the character is doing while time passes. */
	struct FNeedsContext
	{
		/** Summer heat (season or temperature above the heat threshold). */
		bool bHot = false;
		/** Sprinting, carrying loads or other hard work. */
		bool bExerting = false;
		/** Sleeping at home or in a rented room. */
		bool bSleeping = false;
	};

	/** Advances every need by DeltaSeconds of real time. Values stay in 0..100. */
	void DrainNeeds(FNeedsState& State, const FNeedsConfig& Config, const FNeedsContext& Context, double DeltaSeconds);

	/** Drain rate in points per real second for one need in a context (negative while sleep restores it). */
	double NeedRatePerSecond(const FNeedConfig& Config, const FNeedsContext& Context);

	/** Seconds until a need reaches 0 in a context, or a negative number if it is not draining. */
	double SecondsUntilEmpty(double Value, const FNeedConfig& Config, const FNeedsContext& Context);

	/** Combined effect of every need on the body. */
	struct FNeedsEffects
	{
		double StaminaMaxMultiplier = 1.0;
		double StaminaRegenMultiplier = 1.0;
		double EdgeBlur = 0.0;
		double ReactionDelaySeconds = 0.0;
		double DrivingBlur = 0.0;
		bool bNpcReacts = false;
		bool bJobRefusal = false;
		/** Health lost per real second from needs at zero. */
		double HealthLossPerSecond = 0.0;
	};

	/** Effect level for one need value: none above Low, Low between the thresholds, Critical below Critical. */
	const FNeedEffectLevel* SelectEffectLevel(double Value, const FNeedConfig& Config);

	/** Stamina multipliers multiply, blurs and delays take the strongest, flags combine, health loss adds up. */
	FNeedsEffects ComputeNeedsEffects(const FNeedsState& State, const FNeedsConfig& Config);

	/** Food, drink, a bath: adds the item's effect points to each need, capped at 100. Negative values are ignored. */
	struct FConsumableEffects
	{
		std::array<double, NeedCount> Points{0.0, 0.0, 0.0, 0.0};
	};

	void ApplyConsumable(FNeedsState& State, const FConsumableEffects& Effects);
}
