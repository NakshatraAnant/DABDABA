// Copyright DABDABA. All rights reserved.

#include "DabdabaTest.h"
#include "Rules/ProgressionRules.h"

#include <climits>
#include <cmath>

using namespace dabdaba::rules;

DABDABA_TEST(Progression, ParsesTheEconomyFormula)
{
	FXpCurve Curve;
	Curve.Base = 1.0;
	DABDABA_CHECK(ParseXpCurve("xp_to_next = 250 + 50 * (level - 1) ^ 1.35, rounded down", Curve));
	DABDABA_CHECK_EQ(Curve.Base, 250.0);
	DABDABA_CHECK_EQ(Curve.Linear, 50.0);
	DABDABA_CHECK_NEAR(Curve.Exponent, 1.35, 1e-12);
	DABDABA_CHECK(ParseXpCurve("xp_to_next=300+40*(level-1)^1.2", Curve));
	DABDABA_CHECK_EQ(Curve.Base, 300.0);

	FXpCurve Untouched;
	DABDABA_CHECK(!ParseXpCurve("xp = level * 100", Untouched));
	DABDABA_CHECK(!ParseXpCurve("", Untouched));
	DABDABA_CHECK_EQ(Untouched.Base, 250.0);
}

DABDABA_TEST(Progression, XpCurveValues)
{
	const FXpCurve Curve;
	DABDABA_CHECK_EQ(XpToNext(1, Curve), 250);
	DABDABA_CHECK_EQ(XpToNext(2, Curve), 300);
	// 250 + 50 * 9^1.35 = 250 + 50 * 19.4189... = 1220.9 -> 1220
	DABDABA_CHECK_EQ(XpToNext(10, Curve), static_cast<std::int64_t>(std::floor(250.0 + 50.0 * std::pow(9.0, 1.35))));
	DABDABA_CHECK_EQ(XpToNext(100, Curve), 0);
	DABDABA_CHECK_EQ(XpToNext(0, Curve), 0);
	for (int Level = 1; Level < 99; ++Level)
	{
		DABDABA_CHECK(XpToNext(Level + 1, Curve) > XpToNext(Level, Curve));
	}
	DABDABA_CHECK_EQ(TotalXpForLevel(1, Curve), 0);
	DABDABA_CHECK_EQ(TotalXpForLevel(3, Curve), 550);
}

DABDABA_TEST(Progression, LevelFromTotalRoundTrips)
{
	const FXpCurve Curve;
	for (int Level = 1; Level <= 100; Level += 7)
	{
		const FLevelState State = LevelFromTotalXp(TotalXpForLevel(Level, Curve), Curve);
		DABDABA_CHECK_EQ(State.Level, Level);
		DABDABA_CHECK_EQ(State.XpIntoLevel, 0);
	}
	const FLevelState Mid = LevelFromTotalXp(TotalXpForLevel(5, Curve) + 10, Curve);
	DABDABA_CHECK_EQ(Mid.Level, 5);
	DABDABA_CHECK_EQ(Mid.XpIntoLevel, 10);
	DABDABA_CHECK_EQ(LevelFromTotalXp(-5, Curve).Level, 1);
	DABDABA_CHECK_EQ(LevelFromTotalXp(INT64_MAX / 2, Curve).Level, 100);
}

DABDABA_TEST(Progression, AddXpLevelsUpAndCapsAtMax)
{
	const FXpCurve Curve;
	FLevelState State;
	DABDABA_CHECK_EQ(AddXp(State, 100, 0.0, 10.0, Curve), 0);
	DABDABA_CHECK_EQ(State.XpIntoLevel, 100);
	DABDABA_CHECK_EQ(AddXp(State, 450, 0.0, 10.0, Curve), 2); // 550 total = level 3 exactly
	DABDABA_CHECK_EQ(State.Level, 3);
	DABDABA_CHECK_EQ(State.XpIntoLevel, 0);
	DABDABA_CHECK_EQ(AddXp(State, -50, 0.0, 10.0, Curve), 0);
	DABDABA_CHECK_EQ(State.XpIntoLevel, 0);

	FLevelState Top;
	AddXp(Top, INT64_MAX / 4, 0.0, 10.0, Curve);
	DABDABA_CHECK_EQ(Top.Level, 100);
	DABDABA_CHECK_EQ(Top.XpIntoLevel, 0);
	DABDABA_CHECK_EQ(AddXp(Top, 1000, 0.0, 10.0, Curve), 0);
}

DABDABA_TEST(Progression, VipBonusIsCappedAtTenPercent)
{
	// D-033: VIP Basic +5%, VIP Plus +10%; Game design: never above +10%.
	DABDABA_CHECK_EQ(XpBonus(100, 5.0, 10.0), 5);
	DABDABA_CHECK_EQ(XpBonus(100, 10.0, 10.0), 10);
	DABDABA_CHECK_EQ(XpBonus(100, 50.0, 10.0), 10);
	DABDABA_CHECK_EQ(XpBonus(25, 5.0, 10.0), 1);
	DABDABA_CHECK_EQ(XpBonus(-25, 5.0, 10.0), 0);
	FLevelState State;
	AddXp(State, 200, 25.0, 10.0, FXpCurve{});
	DABDABA_CHECK_EQ(State.XpIntoLevel, 220);
}

DABDABA_TEST(Progression, SixSkillsByName)
{
	const char* Names[] = {"Driving", "Shooting", "Fitness", "Mechanics", "Charisma", "Business"};
	for (int Index = 0; Index < SkillCount; ++Index)
	{
		ESkill Skill = ESkill::Count;
		DABDABA_CHECK(SkillFromName(Names[Index], Skill));
		DABDABA_CHECK_EQ(static_cast<int>(Skill), Index);
		DABDABA_CHECK_EQ(std::string(SkillName(Skill)), std::string(Names[Index]));
	}
	ESkill Unknown = ESkill::Count;
	DABDABA_CHECK(!SkillFromName("Hacking", Unknown));
	DABDABA_CHECK(!SkillFromName("driving", Unknown));
}

DABDABA_TEST(Progression, SkillsGrowByUseAndSlowNearTheTop)
{
	const FSkillConfig Config;
	DABDABA_CHECK_NEAR(GainSkill(0.0, 25.0, Config), 0.5, 1e-12);
	const double LowGain = GainSkill(10.0, 100.0, Config) - 10.0;
	const double HighGain = GainSkill(90.0, 100.0, Config) - 90.0;
	DABDABA_CHECK(HighGain < LowGain);
	DABDABA_CHECK(HighGain > 0.0);
	DABDABA_CHECK_EQ(GainSkill(99.9, 1e6, Config), 100.0);
	DABDABA_CHECK_EQ(GainSkill(40.0, -10.0, Config), 40.0);
	DABDABA_CHECK_EQ(GainSkill(150.0, 0.0, Config), 100.0);
}

DABDABA_TEST(Progression, PerksAreSmallAndCapped)
{
	const FSkillConfig Config;
	DABDABA_CHECK_EQ(PerkPercent(0.0, Config), 0.0);
	DABDABA_CHECK_NEAR(PerkPercent(50.0, Config), 5.0, 1e-12);
	DABDABA_CHECK_EQ(PerkPercent(100.0, Config), 10.0);
	DABDABA_CHECK_EQ(PerkPercent(1000.0, Config), 10.0);
	DABDABA_CHECK_EQ(PerkPercent(-20.0, Config), 0.0);
}

DABDABA_TEST(Progression, ReputationIsClamped)
{
	const FReputationConfig Config;
	DABDABA_CHECK_EQ(ApplyReputation(0, 15, Config), 15);
	DABDABA_CHECK_EQ(ApplyReputation(95, 15, Config), 100);
	DABDABA_CHECK_EQ(ApplyReputation(-95, -15, Config), -100);
	DABDABA_CHECK_EQ(ApplyReputation(INT_MAX, INT_MAX, Config), 100);
	DABDABA_CHECK_EQ(ApplyReputation(INT_MIN, INT_MIN, Config), -100);
	DABDABA_CHECK_EQ(ApplyReputation(-100, 30, Config), -70);
}

DABDABA_TEST(Progression, NewPlayerProtectionLastsThreeHours)
{
	DABDABA_CHECK(IsNewPlayerProtected(0, 180));
	DABDABA_CHECK(IsNewPlayerProtected(180 * 60 - 1, 180));
	DABDABA_CHECK(!IsNewPlayerProtected(180 * 60, 180));
	DABDABA_CHECK(MeetsLevelGate(20, 20));
	DABDABA_CHECK(!MeetsLevelGate(9, 10));
}
