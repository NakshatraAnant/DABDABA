// Copyright [Working title]. All rights reserved.

#include "Rules/ProgressionRules.h"

#include <cctype>
#include <cmath>
#include <cstdlib>

namespace bharat::rules
{
	namespace
	{
		/** Tiny cursor over the formula text; skips spaces between tokens. */
		struct FFormulaCursor
		{
			const std::string& Text;
			std::size_t Pos = 0;

			void SkipSpaces()
			{
				while (Pos < Text.size() && std::isspace(static_cast<unsigned char>(Text[Pos])))
				{
					++Pos;
				}
			}

			bool Expect(const char* Token)
			{
				SkipSpaces();
				std::size_t Index = 0;
				while (Token[Index] != '\0')
				{
					if (Pos + Index >= Text.size() || std::tolower(static_cast<unsigned char>(Text[Pos + Index])) != Token[Index])
					{
						return false;
					}
					++Index;
				}
				Pos += Index;
				return true;
			}

			bool Number(double& Out)
			{
				SkipSpaces();
				const std::size_t Start = Pos;
				while (Pos < Text.size() && (std::isdigit(static_cast<unsigned char>(Text[Pos])) || Text[Pos] == '.'))
				{
					++Pos;
				}
				if (Pos == Start)
				{
					return false;
				}
				Out = std::strtod(Text.substr(Start, Pos - Start).c_str(), nullptr);
				return true;
			}
		};
	}

	bool ParseXpCurve(const std::string& Formula, FXpCurve& Out)
	{
		FFormulaCursor Cursor{Formula};
		double Base = 0.0;
		double Linear = 0.0;
		double Exponent = 0.0;
		const bool bOk = Cursor.Expect("xp_to_next") && Cursor.Expect("=") && Cursor.Number(Base) && Cursor.Expect("+")
			&& Cursor.Number(Linear) && Cursor.Expect("*") && Cursor.Expect("(") && Cursor.Expect("level") && Cursor.Expect("-")
			&& Cursor.Expect("1") && Cursor.Expect(")") && Cursor.Expect("^") && Cursor.Number(Exponent);
		if (!bOk || Base <= 0.0 || Linear < 0.0 || Exponent <= 0.0)
		{
			return false;
		}
		Out.Base = Base;
		Out.Linear = Linear;
		Out.Exponent = Exponent;
		return true;
	}

	std::int64_t XpToNext(int Level, const FXpCurve& Curve)
	{
		if (Level < 1 || Level >= Curve.MaxLevel)
		{
			return 0;
		}
		const double Value = Curve.Base + Curve.Linear * std::pow(static_cast<double>(Level - 1), Curve.Exponent);
		return static_cast<std::int64_t>(std::floor(Value + 1e-9));
	}

	std::int64_t TotalXpForLevel(int Level, const FXpCurve& Curve)
	{
		std::int64_t Total = 0;
		const int Target = Clamp(Level, 1, Curve.MaxLevel);
		for (int Current = 1; Current < Target; ++Current)
		{
			Total += XpToNext(Current, Curve);
		}
		return Total;
	}

	FLevelState LevelFromTotalXp(std::int64_t TotalXp, const FXpCurve& Curve)
	{
		FLevelState State;
		std::int64_t Remaining = TotalXp > 0 ? TotalXp : 0;
		while (State.Level < Curve.MaxLevel)
		{
			const std::int64_t Need = XpToNext(State.Level, Curve);
			if (Remaining < Need)
			{
				break;
			}
			Remaining -= Need;
			++State.Level;
		}
		State.XpIntoLevel = State.Level >= Curve.MaxLevel ? 0 : Remaining;
		return State;
	}

	std::int64_t XpBonus(std::int64_t Amount, double BonusPercent, double MaxBonusPercent)
	{
		if (Amount <= 0 || BonusPercent <= 0.0)
		{
			return 0;
		}
		const double Percent = BonusPercent < MaxBonusPercent ? BonusPercent : MaxBonusPercent;
		return static_cast<std::int64_t>(std::floor(static_cast<double>(Amount) * Percent / 100.0 + 1e-9));
	}

	int AddXp(FLevelState& State, std::int64_t Amount, double BonusPercent, double MaxBonusPercent, const FXpCurve& Curve)
	{
		if (Amount <= 0 || State.Level >= Curve.MaxLevel)
		{
			return 0;
		}
		std::int64_t Pool = State.XpIntoLevel + Amount + XpBonus(Amount, BonusPercent, MaxBonusPercent);
		int Gained = 0;
		while (State.Level < Curve.MaxLevel)
		{
			const std::int64_t Need = XpToNext(State.Level, Curve);
			if (Pool < Need)
			{
				break;
			}
			Pool -= Need;
			++State.Level;
			++Gained;
		}
		State.XpIntoLevel = State.Level >= Curve.MaxLevel ? 0 : Pool;
		return Gained;
	}

	namespace
	{
		constexpr std::array<const char*, SkillCount> SkillNames{"Driving", "Shooting", "Fitness", "Mechanics", "Charisma", "Business"};
	}

	bool SkillFromName(const std::string& Name, ESkill& Out)
	{
		for (int Index = 0; Index < SkillCount; ++Index)
		{
			if (Name == SkillNames[static_cast<std::size_t>(Index)])
			{
				Out = static_cast<ESkill>(Index);
				return true;
			}
		}
		return false;
	}

	const char* SkillName(ESkill Skill)
	{
		const int Index = static_cast<int>(Skill);
		return Index >= 0 && Index < SkillCount ? SkillNames[static_cast<std::size_t>(Index)] : "";
	}

	double GainSkill(double Current, double Xp, const FSkillConfig& Config)
	{
		const double Value = Clamp(Current, 0.0, Config.SkillMax);
		if (Xp <= 0.0 || Config.SkillMax <= 0.0)
		{
			return Value;
		}
		const double Factor = 1.0 - Clamp(Config.Diminish, 0.0, 1.0) * Value / Config.SkillMax;
		return Clamp(Value + Xp * Config.GainPerXp * Factor, 0.0, Config.SkillMax);
	}

	double PerkPercent(double Skill, const FSkillConfig& Config)
	{
		if (Config.SkillMax <= 0.0)
		{
			return 0.0;
		}
		return Clamp(Config.PerkCapPercent * Skill / Config.SkillMax, 0.0, Config.PerkCapPercent);
	}

	int ApplyReputation(int Current, int Delta, const FReputationConfig& Config)
	{
		// Widen first so extreme inputs cannot overflow before clamping.
		const std::int64_t Sum = static_cast<std::int64_t>(Current) + static_cast<std::int64_t>(Delta);
		return static_cast<int>(Clamp<std::int64_t>(Sum, Config.Min, Config.Max));
	}

	bool IsNewPlayerProtected(std::int64_t PlaytimeSeconds, int ProtectionMinutes)
	{
		return PlaytimeSeconds < static_cast<std::int64_t>(ProtectionMinutes) * 60;
	}
}
