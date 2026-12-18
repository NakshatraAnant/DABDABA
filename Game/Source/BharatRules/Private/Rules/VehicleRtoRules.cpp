// Copyright [Working title]. All rights reserved.

#include "Rules/VehicleRtoRules.h"

#include <algorithm>

namespace bharat::rules
{
	namespace
	{
		std::uint64_t SplitMix(std::uint64_t& State)
		{
			std::uint64_t Z = (State += 0x9E3779B97F4A7C15ull);
			Z = (Z ^ (Z >> 30)) * 0xBF58476D1CE4E5B9ull;
			Z = (Z ^ (Z >> 27)) * 0x94D049BB133111EBull;
			return Z ^ (Z >> 31);
		}

		void Fail(FRtoCourseState& State, ERtoFault Fault)
		{
			State.Outcome = ERtoOutcome::Failed;
			State.FailingFault = static_cast<int>(Fault);
		}
	}

	std::vector<int> PickQuizQuestions(int BankSize, int Count, std::uint64_t Seed)
	{
		std::vector<int> Indices;
		if (BankSize <= 0 || Count <= 0)
		{
			return Indices;
		}
		Indices.reserve(static_cast<std::size_t>(BankSize));
		for (int Index = 0; Index < BankSize; ++Index)
		{
			Indices.push_back(Index);
		}
		// Fisher-Yates with a seeded generator: the same seed always gives the same paper.
		std::uint64_t State = Seed;
		for (int Index = BankSize - 1; Index > 0; --Index)
		{
			const int Swap = static_cast<int>(SplitMix(State) % static_cast<std::uint64_t>(Index + 1));
			std::swap(Indices[static_cast<std::size_t>(Index)], Indices[static_cast<std::size_t>(Swap)]);
		}
		Indices.resize(static_cast<std::size_t>(std::min(Count, BankSize)));
		return Indices;
	}

	FRtoQuizResult ScoreQuiz(const std::vector<int>& Answers, const std::vector<int>& CorrectOptions, const FRtoQuizConfig& Config, int SecondsTaken)
	{
		FRtoQuizResult Result;
		const std::size_t Count = std::min(Answers.size(), CorrectOptions.size());
		for (std::size_t Index = 0; Index < Count; ++Index)
		{
			if (Answers[Index] >= 0)
			{
				++Result.Answered;
				Result.Correct += Answers[Index] == CorrectOptions[Index] ? 1 : 0;
			}
		}
		Result.bTimedOut = Config.TimeLimitSeconds > 0 && SecondsTaken > Config.TimeLimitSeconds;
		Result.bPassed = !Result.bTimedOut && Result.Correct >= Config.PassCorrect;
		return Result;
	}

	bool IsCriticalFault(ERtoFault Fault)
	{
		switch (Fault)
		{
		case ERtoFault::Overspeed:
		case ERtoFault::ConeTouched:
		case ERtoFault::FootDown:
		case ERtoFault::RollBack:
		case ERtoFault::NoIndicator:
			return false;
		default:
			return true;
		}
	}

	void RecordFault(FRtoCourseState& State, ERtoFault Fault, const FRtoCourseConfig& Config)
	{
		if (State.Outcome != ERtoOutcome::InProgress)
		{
			return;
		}
		if (Fault == ERtoFault::Stall)
		{
			++State.StallCount;
			// A geared bike may stall once; the second stall, or any stall in a car or auto, fails.
			if (Config.bStallIsCritical || State.StallCount > 1)
			{
				Fail(State, Fault);
			}
			else
			{
				++State.MinorFaults;
			}
		}
		else if (IsCriticalFault(Fault))
		{
			Fail(State, Fault);
		}
		else
		{
			++State.MinorFaults;
		}
		if (State.Outcome == ERtoOutcome::InProgress && State.MinorFaults > Config.MaxMinorFaults)
		{
			Fail(State, Fault);
		}
	}

	void TickCourse(FRtoCourseState& State, double Seconds, double SpeedKmh, const FRtoCourseConfig& Config)
	{
		if (State.Outcome != ERtoOutcome::InProgress)
		{
			return;
		}
		const double Dt = std::max(Seconds, 0.0);
		State.ElapsedSeconds += Dt;
		State.SecondsSinceOverspeed += Dt;
		if (Config.TimeLimitSeconds > 0 && State.ElapsedSeconds > static_cast<double>(Config.TimeLimitSeconds))
		{
			RecordFault(State, ERtoFault::TimeOut, Config);
			return;
		}
		if (SpeedKmh > Config.SpeedLimitKmh && State.SecondsSinceOverspeed >= 3.0)
		{
			State.SecondsSinceOverspeed = 0.0;
			RecordFault(State, ERtoFault::Overspeed, Config);
		}
	}

	void PassGate(FRtoCourseState& State, int GateIndex, const FRtoCourseConfig& Config)
	{
		if (State.Outcome != ERtoOutcome::InProgress || GateIndex < State.NextGate)
		{
			return;
		}
		if (GateIndex > State.NextGate)
		{
			RecordFault(State, ERtoFault::MissedGate, Config);
			return;
		}
		++State.NextGate;
		if (State.GateCount > 0 && State.NextGate >= State.GateCount)
		{
			State.Outcome = ERtoOutcome::Passed;
		}
	}
}
