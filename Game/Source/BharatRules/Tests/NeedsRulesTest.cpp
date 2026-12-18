// Copyright [Working title]. All rights reserved.

#include "BharatTest.h"
#include "Rules/NeedsRules.h"

using namespace bharat::rules;

namespace
{
	const FNeedConfig& NeedOf(const FNeedsConfig& Config, ENeed Need)
	{
		return Config.Needs[static_cast<std::size_t>(Need)];
	}
}

BHARAT_TEST(Needs, DrainTimesMatchTheDesignTable)
{
	// Game design, "Body needs": hunger ~2 h, thirst ~1.5 h, energy ~4 h awake, hygiene ~6 h.
	const FNeedsConfig Config = MakeDefaultNeedsConfig();
	const FNeedsContext Resting;
	BHARAT_CHECK_NEAR(SecondsUntilEmpty(100.0, NeedOf(Config, ENeed::Hunger), Resting), 2 * 3600, 1e-6);
	BHARAT_CHECK_NEAR(SecondsUntilEmpty(100.0, NeedOf(Config, ENeed::Thirst), Resting), 1.5 * 3600, 1e-6);
	BHARAT_CHECK_NEAR(SecondsUntilEmpty(100.0, NeedOf(Config, ENeed::Energy), Resting), 4 * 3600, 1e-6);
	BHARAT_CHECK_NEAR(SecondsUntilEmpty(100.0, NeedOf(Config, ENeed::Hygiene), Resting), 6 * 3600, 1e-6);
}

BHARAT_TEST(Needs, DrainInSmallTicksEqualsOneBigTick)
{
	const FNeedsConfig Config = MakeDefaultNeedsConfig();
	FNeedsState Ticked;
	FNeedsState Once;
	const FNeedsContext Context;
	for (int Second = 0; Second < 1800; ++Second)
	{
		DrainNeeds(Ticked, Config, Context, 1.0);
	}
	DrainNeeds(Once, Config, Context, 1800.0);
	for (int Index = 0; Index < NeedCount; ++Index)
	{
		BHARAT_CHECK_NEAR(Ticked.Values[static_cast<std::size_t>(Index)], Once.Values[static_cast<std::size_t>(Index)], 1e-6);
	}
	// Half an hour costs a quarter of hunger.
	BHARAT_CHECK_NEAR(Once.Get(ENeed::Hunger), 75.0, 1e-9);
}

BHARAT_TEST(Needs, ThirstDrainsFasterInSummerHeat)
{
	const FNeedsConfig Config = MakeDefaultNeedsConfig();
	FNeedsContext Hot;
	Hot.bHot = true;
	const double Normal = SecondsUntilEmpty(100.0, NeedOf(Config, ENeed::Thirst), FNeedsContext{});
	const double InHeat = SecondsUntilEmpty(100.0, NeedOf(Config, ENeed::Thirst), Hot);
	BHARAT_CHECK(InHeat < Normal);
	BHARAT_CHECK_NEAR(InHeat, 3600.0, 1e-6);
	// Heat does not change hunger.
	BHARAT_CHECK_NEAR(SecondsUntilEmpty(100.0, NeedOf(Config, ENeed::Hunger), Hot), 7200.0, 1e-6);
}

BHARAT_TEST(Needs, SleepRestoresEnergyAndSlowsTheRest)
{
	const FNeedsConfig Config = MakeDefaultNeedsConfig();
	FNeedsState State;
	State.Set(ENeed::Energy, 10.0);
	FNeedsContext Sleeping;
	Sleeping.bSleeping = true;
	Sleeping.bExerting = true; // ignored while asleep
	DrainNeeds(State, Config, Sleeping, 1800.0);
	BHARAT_CHECK_NEAR(State.Get(ENeed::Energy), 60.0, 1e-9);
	BHARAT_CHECK_NEAR(State.Get(ENeed::Hunger), 100.0 - 0.5 * 100.0 * 1800.0 / 7200.0, 1e-9);
	DrainNeeds(State, Config, Sleeping, 3600.0);
	BHARAT_CHECK_NEAR(State.Get(ENeed::Energy), 100.0, 1e-9);
}

BHARAT_TEST(Needs, ExertionDrainsFaster)
{
	const FNeedsConfig Config = MakeDefaultNeedsConfig();
	FNeedsContext Sprinting;
	Sprinting.bExerting = true;
	BHARAT_CHECK_NEAR(SecondsUntilEmpty(100.0, NeedOf(Config, ENeed::Thirst), Sprinting), 2700.0, 1e-6);
	BHARAT_CHECK(NeedRatePerSecond(NeedOf(Config, ENeed::Hunger), Sprinting) > NeedRatePerSecond(NeedOf(Config, ENeed::Hunger), FNeedsContext{}));
}

BHARAT_TEST(Needs, ValuesNeverLeaveTheRange)
{
	const FNeedsConfig Config = MakeDefaultNeedsConfig();
	FNeedsState State;
	DrainNeeds(State, Config, FNeedsContext{}, 1e7);
	for (double Value : State.Values)
	{
		BHARAT_CHECK_EQ(Value, 0.0);
	}
	FConsumableEffects Thali;
	Thali.Points[static_cast<std::size_t>(ENeed::Hunger)] = 80.0;
	Thali.Points[static_cast<std::size_t>(ENeed::Thirst)] = 10.0;
	Thali.Points[static_cast<std::size_t>(ENeed::Energy)] = -50.0; // negative effects are ignored
	ApplyConsumable(State, Thali);
	BHARAT_CHECK_EQ(State.Get(ENeed::Hunger), 80.0);
	BHARAT_CHECK_EQ(State.Get(ENeed::Thirst), 10.0);
	BHARAT_CHECK_EQ(State.Get(ENeed::Energy), 0.0);
	ApplyConsumable(State, Thali);
	BHARAT_CHECK_EQ(State.Get(ENeed::Hunger), 100.0);
}

BHARAT_TEST(Needs, NoEffectsWhenSatisfied)
{
	const FNeedsEffects Effects = ComputeNeedsEffects(FNeedsState{}, MakeDefaultNeedsConfig());
	BHARAT_CHECK_EQ(Effects.StaminaMaxMultiplier, 1.0);
	BHARAT_CHECK_EQ(Effects.EdgeBlur, 0.0);
	BHARAT_CHECK_EQ(Effects.ReactionDelaySeconds, 0.0);
	BHARAT_CHECK(!Effects.bNpcReacts);
	BHARAT_CHECK(!Effects.bJobRefusal);
	BHARAT_CHECK_EQ(Effects.HealthLossPerSecond, 0.0);
}

BHARAT_TEST(Needs, LowThirstBlursTheScreenEdges)
{
	const FNeedsConfig Config = MakeDefaultNeedsConfig();
	FNeedsState State;
	State.Set(ENeed::Thirst, 28.0); // Health mockup: "28% · drink soon"
	FNeedsEffects Effects = ComputeNeedsEffects(State, Config);
	BHARAT_CHECK_NEAR(Effects.EdgeBlur, 0.25, 1e-9);
	BHARAT_CHECK(Effects.StaminaMaxMultiplier < 1.0);
	State.Set(ENeed::Thirst, 5.0);
	Effects = ComputeNeedsEffects(State, Config);
	BHARAT_CHECK_NEAR(Effects.EdgeBlur, 0.6, 1e-9);
}

BHARAT_TEST(Needs, HungerWeakensStaminaThenCostsHealth)
{
	const FNeedsConfig Config = MakeDefaultNeedsConfig();
	FNeedsState State;
	State.Set(ENeed::Hunger, 20.0);
	BHARAT_CHECK_NEAR(ComputeNeedsEffects(State, Config).StaminaMaxMultiplier, 0.85, 1e-9);
	BHARAT_CHECK_EQ(ComputeNeedsEffects(State, Config).HealthLossPerSecond, 0.0);
	State.Set(ENeed::Hunger, 0.0);
	const FNeedsEffects Starving = ComputeNeedsEffects(State, Config);
	BHARAT_CHECK_NEAR(Starving.StaminaMaxMultiplier, 0.6, 1e-9);
	BHARAT_CHECK_NEAR(Starving.HealthLossPerSecond, 1.0 / 60.0, 1e-12);
}

BHARAT_TEST(Needs, TiredPlayersReactSlowerAndBlurWhenDriving)
{
	const FNeedsConfig Config = MakeDefaultNeedsConfig();
	FNeedsState State;
	State.Set(ENeed::Energy, 20.0);
	FNeedsEffects Effects = ComputeNeedsEffects(State, Config);
	BHARAT_CHECK_NEAR(Effects.ReactionDelaySeconds, 0.15, 1e-9);
	BHARAT_CHECK_EQ(Effects.DrivingBlur, 0.0);
	State.Set(ENeed::Energy, 2.0);
	Effects = ComputeNeedsEffects(State, Config);
	BHARAT_CHECK_NEAR(Effects.ReactionDelaySeconds, 0.35, 1e-9);
	BHARAT_CHECK_NEAR(Effects.DrivingBlur, 0.5, 1e-9);
}

BHARAT_TEST(Needs, PoorHygieneMakesNpcsReactThenJobsRefuse)
{
	const FNeedsConfig Config = MakeDefaultNeedsConfig();
	FNeedsState State;
	State.Set(ENeed::Hygiene, 25.0);
	FNeedsEffects Effects = ComputeNeedsEffects(State, Config);
	BHARAT_CHECK(Effects.bNpcReacts);
	BHARAT_CHECK(!Effects.bJobRefusal);
	State.Set(ENeed::Hygiene, 10.0);
	Effects = ComputeNeedsEffects(State, Config);
	BHARAT_CHECK(Effects.bNpcReacts);
	BHARAT_CHECK(Effects.bJobRefusal);
}

BHARAT_TEST(Needs, EffectsCombineAcrossNeeds)
{
	const FNeedsConfig Config = MakeDefaultNeedsConfig();
	FNeedsState State;
	State.Set(ENeed::Hunger, 5.0);
	State.Set(ENeed::Thirst, 5.0);
	const FNeedsEffects Effects = ComputeNeedsEffects(State, Config);
	BHARAT_CHECK_NEAR(Effects.StaminaMaxMultiplier, 0.6 * 0.7, 1e-9);
	BHARAT_CHECK_NEAR(Effects.StaminaRegenMultiplier, 0.5 * 0.7, 1e-9);
}
