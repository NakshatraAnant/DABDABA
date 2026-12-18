// Copyright [Working title]. All rights reserved.

#include "BharatTest.h"
#include "Rules/ProgressionRules.h"

#include <climits>
#include <cmath>

using namespace bharat::rules;

BHARAT_TEST(Progression, ParsesTheEconomyFormula)
{
	FXpCurve Curve;
	Curve.Base = 1.0;
	BHARAT_CHECK(ParseXpCurve("xp_to_next = 250 + 50 * (level - 1) ^ 1.35, rounded down", Curve));
	BHARAT_CHECK_EQ(Curve.Base, 250.0);
	BHARAT_CHECK_EQ(Curve.Linear, 50.0);
	BHARAT_CHECK_NEAR(Curve.Exponent, 1.35, 1e-12);
	BHARAT_CHECK(ParseXpCurve("xp_to_next=300+40*(level-1)^1.2", Curve));
	BHARAT_CHECK_EQ(Curve.Base, 300.0);

	FXpCurve Untouched;
	BHARAT_CHECK(!ParseXpCurve("xp = level * 100", Untouched));
	BHARAT_CHECK(!ParseXpCurve("", Untouched));
	BHARAT_CHECK_EQ(Untouched.Base, 250.0);
}

BHARAT_TEST(Progression, XpCurveValues)
{
	const FXpCurve Curve;
	BHARAT_CHECK_EQ(XpToNext(1, Curve), 250);
	BHARAT_CHECK_EQ(XpToNext(2, Curve), 300);
	// 250 + 50 * 9^1.35 = 250 + 50 * 19.4189... = 1220.9 -> 1220
	BHARAT_CHECK_EQ(XpToNext(10, Curve), static_cast<std::int64_t>(std::floor(250.0 + 50.0 * std::pow(9.0, 1.35))));
	BHARAT_CHECK_EQ(XpToNext(100, Curve), 0);
	BHARAT_CHECK_EQ(XpToNext(0, Curve), 0);
	for (int Level = 1; Level < 99; ++Level)
	{
		BHARAT_CHECK(XpToNext(Level + 1, Curve) > XpToNext(Level, Curve));
	}
	BHARAT_CHECK_EQ(TotalXpForLevel(1, Curve), 0);
	BHARAT_CHECK_EQ(TotalXpForLevel(3, Curve), 550);
}

BHARAT_TEST(Progression, LevelFromTotalRoundTrips)
{
	const FXpCurve Curve;
	for (int Level = 1; Level <= 100; Level += 7)
	{
		const FLevelState State = LevelFromTotalXp(TotalXpForLevel(Level, Curve), Curve);
		BHARAT_CHECK_EQ(State.Level, Level);
		BHARAT_CHECK_EQ(State.XpIntoLevel, 0);
	}
	const FLevelState Mid = LevelFromTotalXp(TotalXpForLevel(5, Curve) + 10, Curve);
	BHARAT_CHECK_EQ(Mid.Level, 5);
	BHARAT_CHECK_EQ(Mid.XpIntoLevel, 10);
	BHARAT_CHECK_EQ(LevelFromTotalXp(-5, Curve).Level, 1);
	BHARAT_CHECK_EQ(LevelFromTotalXp(INT64_MAX / 2, Curve).Level, 100);
}

BHARAT_TEST(Progression, AddXpLevelsUpAndCapsAtMax)
{
	const FXpCurve Curve;
	FLevelState State;
	BHARAT_CHECK_EQ(AddXp(State, 100, 0.0, 10.0, Curve), 0);
	BHARAT_CHECK_EQ(State.XpIntoLevel, 100);
	BHARAT_CHECK_EQ(AddXp(State, 450, 0.0, 10.0, Curve), 2); // 550 total = level 3 exactly
	BHARAT_CHECK_EQ(State.Level, 3);
	BHARAT_CHECK_EQ(State.XpIntoLevel, 0);
	BHARAT_CHECK_EQ(AddXp(State, -50, 0.0, 10.0, Curve), 0);
	BHARAT_CHECK_EQ(State.XpIntoLevel, 0);

	FLevelState Top;
	AddXp(Top, INT64_MAX / 4, 0.0, 10.0, Curve);
	BHARAT_CHECK_EQ(Top.Level, 100);
	BHARAT_CHECK_EQ(Top.XpIntoLevel, 0);
	BHARAT_CHECK_EQ(AddXp(Top, 1000, 0.0, 10.0, Curve), 0);
}

BHARAT_TEST(Progression, VipBonusIsCappedAtTenPercent)
{
	// D-033: VIP Basic +5%, VIP Plus +10%; Game design: never above +10%.
	BHARAT_CHECK_EQ(XpBonus(100, 5.0, 10.0), 5);
	BHARAT_CHECK_EQ(XpBonus(100, 10.0, 10.0), 10);
	BHARAT_CHECK_EQ(XpBonus(100, 50.0, 10.0), 10);
	BHARAT_CHECK_EQ(XpBonus(25, 5.0, 10.0), 1);
	BHARAT_CHECK_EQ(XpBonus(-25, 5.0, 10.0), 0);
	FLevelState State;
	AddXp(State, 200, 25.0, 10.0, FXpCurve{});
	BHARAT_CHECK_EQ(State.XpIntoLevel, 220);
}

BHARAT_TEST(Progression, SixSkillsByName)
{
	const char* Names[] = {"Driving", "Shooting", "Fitness", "Mechanics", "Charisma", "Business"};
	for (int Index = 0; Index < SkillCount; ++Index)
	{
		ESkill Skill = ESkill::Count;
		BHARAT_CHECK(SkillFromName(Names[Index], Skill));
		BHARAT_CHECK_EQ(static_cast<int>(Skill), Index);
		BHARAT_CHECK_EQ(std::string(SkillName(Skill)), std::string(Names[Index]));
	}
	ESkill Unknown = ESkill::Count;
	BHARAT_CHECK(!SkillFromName("Hacking", Unknown));
	BHARAT_CHECK(!SkillFromName("driving", Unknown));
}

BHARAT_TEST(Progression, SkillsGrowByUseAndSlowNearTheTop)
{
	const FSkillConfig Config;
	BHARAT_CHECK_NEAR(GainSkill(0.0, 25.0, Config), 0.5, 1e-12);
	const double LowGain = GainSkill(10.0, 100.0, Config) - 10.0;
	const double HighGain = GainSkill(90.0, 100.0, Config) - 90.0;
	BHARAT_CHECK(HighGain < LowGain);
	BHARAT_CHECK(HighGain > 0.0);
	BHARAT_CHECK_EQ(GainSkill(99.9, 1e6, Config), 100.0);
	BHARAT_CHECK_EQ(GainSkill(40.0, -10.0, Config), 40.0);
	BHARAT_CHECK_EQ(GainSkill(150.0, 0.0, Config), 100.0);
}

BHARAT_TEST(Progression, PerksAreSmallAndCapped)
{
	const FSkillConfig Config;
	BHARAT_CHECK_EQ(PerkPercent(0.0, Config), 0.0);
	BHARAT_CHECK_NEAR(PerkPercent(50.0, Config), 5.0, 1e-12);
	BHARAT_CHECK_EQ(PerkPercent(100.0, Config), 10.0);
	BHARAT_CHECK_EQ(PerkPercent(1000.0, Config), 10.0);
	BHARAT_CHECK_EQ(PerkPercent(-20.0, Config), 0.0);
}

BHARAT_TEST(Progression, ReputationIsClamped)
{
	const FReputationConfig Config;
	BHARAT_CHECK_EQ(ApplyReputation(0, 15, Config), 15);
	BHARAT_CHECK_EQ(ApplyReputation(95, 15, Config), 100);
	BHARAT_CHECK_EQ(ApplyReputation(-95, -15, Config), -100);
	BHARAT_CHECK_EQ(ApplyReputation(INT_MAX, INT_MAX, Config), 100);
	BHARAT_CHECK_EQ(ApplyReputation(INT_MIN, INT_MIN, Config), -100);
	BHARAT_CHECK_EQ(ApplyReputation(-100, 30, Config), -70);
}

BHARAT_TEST(Progression, NewPlayerProtectionLastsThreeHours)
{
	BHARAT_CHECK(IsNewPlayerProtected(0, 180));
	BHARAT_CHECK(IsNewPlayerProtected(180 * 60 - 1, 180));
	BHARAT_CHECK(!IsNewPlayerProtected(180 * 60, 180));
	BHARAT_CHECK(MeetsLevelGate(20, 20));
	BHARAT_CHECK(!MeetsLevelGate(9, 10));
}
