// Copyright [Working title]. All rights reserved.

#include "Rules/NeedsRules.h"

namespace bharat::rules
{
	FNeedsConfig MakeDefaultNeedsConfig()
	{
		FNeedsConfig Config;

		FNeedConfig& Hunger = Config.Needs[static_cast<std::size_t>(ENeed::Hunger)];
		Hunger.DrainRealSeconds = 7200.0;
		Hunger.ExertionDrainMultiplier = 1.5;
		Hunger.SleepDrainMultiplier = 0.5;
		Hunger.LowThreshold = 30.0;
		Hunger.CriticalThreshold = 10.0;
		Hunger.Low.StaminaMaxMultiplier = 0.85;
		Hunger.Low.StaminaRegenMultiplier = 0.8;
		Hunger.Critical.StaminaMaxMultiplier = 0.6;
		Hunger.Critical.StaminaRegenMultiplier = 0.5;
		Hunger.HealthLossPerMinuteAtZero = 1.0;

		FNeedConfig& Thirst = Config.Needs[static_cast<std::size_t>(ENeed::Thirst)];
		Thirst.DrainRealSeconds = 5400.0;
		Thirst.HeatDrainMultiplier = 1.5;
		Thirst.ExertionDrainMultiplier = 2.0;
		Thirst.SleepDrainMultiplier = 0.5;
		Thirst.LowThreshold = 30.0;
		Thirst.CriticalThreshold = 10.0;
		Thirst.Low.StaminaMaxMultiplier = 0.9;
		Thirst.Low.EdgeBlur = 0.25;
		Thirst.Critical.StaminaMaxMultiplier = 0.7;
		Thirst.Critical.StaminaRegenMultiplier = 0.7;
		Thirst.Critical.EdgeBlur = 0.6;

		FNeedConfig& Energy = Config.Needs[static_cast<std::size_t>(ENeed::Energy)];
		Energy.DrainRealSeconds = 14400.0;
		Energy.ExertionDrainMultiplier = 1.25;
		Energy.SleepRestoreRealSeconds = 3600.0;
		Energy.LowThreshold = 25.0;
		Energy.CriticalThreshold = 10.0;
		Energy.Low.StaminaRegenMultiplier = 0.85;
		Energy.Low.ReactionDelaySeconds = 0.15;
		Energy.Critical.StaminaRegenMultiplier = 0.6;
		Energy.Critical.ReactionDelaySeconds = 0.35;
		Energy.Critical.DrivingBlur = 0.5;

		FNeedConfig& Hygiene = Config.Needs[static_cast<std::size_t>(ENeed::Hygiene)];
		Hygiene.DrainRealSeconds = 21600.0;
		Hygiene.ExertionDrainMultiplier = 1.5;
		Hygiene.SleepDrainMultiplier = 0.5;
		Hygiene.LowThreshold = 30.0;
		Hygiene.CriticalThreshold = 15.0;
		Hygiene.Low.bNpcReacts = true;
		Hygiene.Critical.bNpcReacts = true;
		Hygiene.Critical.bJobRefusal = true;

		return Config;
	}

	double NeedRatePerSecond(const FNeedConfig& Config, const FNeedsContext& Context)
	{
		if (Context.bSleeping && Config.SleepRestoreRealSeconds > 0.0)
		{
			return -NeedMax / Config.SleepRestoreRealSeconds;
		}
		if (Config.DrainRealSeconds <= 0.0)
		{
			return 0.0;
		}
		double Rate = NeedMax / Config.DrainRealSeconds;
		if (Context.bHot)
		{
			Rate *= Config.HeatDrainMultiplier;
		}
		if (Context.bSleeping)
		{
			Rate *= Config.SleepDrainMultiplier;
		}
		else if (Context.bExerting)
		{
			// Nobody sprints in their sleep, so exertion only counts while awake.
			Rate *= Config.ExertionDrainMultiplier;
		}
		return Rate > 0.0 ? Rate : 0.0;
	}

	void DrainNeeds(FNeedsState& State, const FNeedsConfig& Config, const FNeedsContext& Context, double DeltaSeconds)
	{
		if (DeltaSeconds <= 0.0)
		{
			return;
		}
		for (int Index = 0; Index < NeedCount; ++Index)
		{
			const ENeed Need = static_cast<ENeed>(Index);
			const double Rate = NeedRatePerSecond(Config.Needs[static_cast<std::size_t>(Index)], Context);
			State.Set(Need, State.Get(Need) - Rate * DeltaSeconds);
		}
	}

	double SecondsUntilEmpty(double Value, const FNeedConfig& Config, const FNeedsContext& Context)
	{
		const double Rate = NeedRatePerSecond(Config, Context);
		if (Rate <= 0.0)
		{
			return -1.0;
		}
		return Value <= 0.0 ? 0.0 : Value / Rate;
	}

	const FNeedEffectLevel* SelectEffectLevel(double Value, const FNeedConfig& Config)
	{
		if (Value < Config.CriticalThreshold)
		{
			return &Config.Critical;
		}
		if (Value < Config.LowThreshold)
		{
			return &Config.Low;
		}
		return nullptr;
	}

	FNeedsEffects ComputeNeedsEffects(const FNeedsState& State, const FNeedsConfig& Config)
	{
		FNeedsEffects Out;
		for (int Index = 0; Index < NeedCount; ++Index)
		{
			const FNeedConfig& NeedConfig = Config.Needs[static_cast<std::size_t>(Index)];
			const double Value = State.Values[static_cast<std::size_t>(Index)];
			if (const FNeedEffectLevel* Level = SelectEffectLevel(Value, NeedConfig))
			{
				Out.StaminaMaxMultiplier *= Clamp(Level->StaminaMaxMultiplier, 0.0, 1.0);
				Out.StaminaRegenMultiplier *= Clamp(Level->StaminaRegenMultiplier, 0.0, 1.0);
				Out.EdgeBlur = Level->EdgeBlur > Out.EdgeBlur ? Level->EdgeBlur : Out.EdgeBlur;
				Out.ReactionDelaySeconds = Level->ReactionDelaySeconds > Out.ReactionDelaySeconds ? Level->ReactionDelaySeconds : Out.ReactionDelaySeconds;
				Out.DrivingBlur = Level->DrivingBlur > Out.DrivingBlur ? Level->DrivingBlur : Out.DrivingBlur;
				Out.bNpcReacts = Out.bNpcReacts || Level->bNpcReacts;
				Out.bJobRefusal = Out.bJobRefusal || Level->bJobRefusal;
			}
			if (Value <= 0.0 && NeedConfig.HealthLossPerMinuteAtZero > 0.0)
			{
				Out.HealthLossPerSecond += NeedConfig.HealthLossPerMinuteAtZero / 60.0;
			}
		}
		Out.EdgeBlur = Clamp(Out.EdgeBlur, 0.0, 1.0);
		Out.DrivingBlur = Clamp(Out.DrivingBlur, 0.0, 1.0);
		return Out;
	}

	void ApplyConsumable(FNeedsState& State, const FConsumableEffects& Effects)
	{
		for (int Index = 0; Index < NeedCount; ++Index)
		{
			const double Points = Effects.Points[static_cast<std::size_t>(Index)];
			if (Points > 0.0)
			{
				const ENeed Need = static_cast<ENeed>(Index);
				State.Set(Need, State.Get(Need) + Points);
			}
		}
	}
}
