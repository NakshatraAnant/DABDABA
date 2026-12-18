// Copyright [Working title]. All rights reserved.
//
// RTO licence tests (PLAN.md M4.6): the learner's quiz and the driving test. Modelled on the real procedure: a
// computer quiz on rules and signs for the learner's licence, then a supervised course ride for each class.

#pragma once

#include "Rules/RulesCommon.h"

#include <cstdint>
#include <vector>

namespace bharat::rules
{
	struct FRtoQuizConfig
	{
		int QuestionsPerTest = 15;
		/** Correct answers needed to pass (the real test asks 9 of 15). */
		int PassCorrect = 9;
		int TimeLimitSeconds = 600;
	};

	/**
	 * Picks QuestionsPerTest distinct indices out of BankSize with a seeded shuffle, so the server can recreate the
	 * same paper from the seed it stored. Returns fewer when the bank is smaller.
	 */
	std::vector<int> PickQuizQuestions(int BankSize, int Count, std::uint64_t Seed);

	struct FRtoQuizResult
	{
		int Correct = 0;
		int Answered = 0;
		bool bPassed = false;
		bool bTimedOut = false;
	};

	/** Scores a paper: Answers[i] is the chosen option (-1 unanswered); CorrectOptions[i] the right one. */
	FRtoQuizResult ScoreQuiz(const std::vector<int>& Answers, const std::vector<int>& CorrectOptions, const FRtoQuizConfig& Config, int SecondsTaken);

	enum class ERtoFault : int
	{
		/** Minor: over the course speed limit, touching a cone, putting a foot down on a two-wheeler, rolling back. */
		Overspeed,
		ConeTouched,
		FootDown,
		RollBack,
		NoIndicator,
		/** Critical: any of these fails the test at once. */
		MissedGate,
		Collision,
		Fall,
		Stall,
		LeftCourse,
		TimeOut
	};

	bool IsCriticalFault(ERtoFault Fault);

	struct FRtoCourseConfig
	{
		int MaxMinorFaults = 3;
		int TimeLimitSeconds = 240;
		double SpeedLimitKmh = 25.0;
		/** A stall is critical only for cars and autos (a geared bike may stall once and restart). */
		bool bStallIsCritical = true;
	};

	enum class ERtoOutcome : int
	{
		InProgress,
		Passed,
		Failed
	};

	struct FRtoCourseState
	{
		int NextGate = 0;
		int GateCount = 0;
		int MinorFaults = 0;
		int StallCount = 0;
		double ElapsedSeconds = 0.0;
		ERtoOutcome Outcome = ERtoOutcome::InProgress;
		/** The fault that ended the test, when it failed. */
		int FailingFault = -1;
		/** Seconds since the last over-speed fault, so holding the speed over the limit costs one fault per 3 s. */
		double SecondsSinceOverspeed = 1e9;
	};

	/** Records a fault and updates the outcome. Faults after the test has ended are ignored. */
	void RecordFault(FRtoCourseState& State, ERtoFault Fault, const FRtoCourseConfig& Config);

	/** Advances time and checks the speed limit; over-speed costs one minor fault per 3 s held. */
	void TickCourse(FRtoCourseState& State, double Seconds, double SpeedKmh, const FRtoCourseConfig& Config);

	/**
	 * A gate was crossed. Crossing the expected gate advances; crossing a later gate means one was skipped (critical).
	 * Crossing the last gate with the test still running passes it.
	 */
	void PassGate(FRtoCourseState& State, int GateIndex, const FRtoCourseConfig& Config);
}
