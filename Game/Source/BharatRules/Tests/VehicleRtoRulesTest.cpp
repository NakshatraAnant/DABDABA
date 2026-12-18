// Copyright [Working title]. All rights reserved.

#include "BharatTest.h"
#include "Rules/VehicleRtoRules.h"

#include <set>

using namespace bharat::rules;

BHARAT_TEST(VehicleRtoRules, QuizPaperIsDeterministicAndDistinct)
{
	const std::vector<int> A = PickQuizQuestions(32, 15, 1234);
	const std::vector<int> B = PickQuizQuestions(32, 15, 1234);
	const std::vector<int> C = PickQuizQuestions(32, 15, 9999);
	BHARAT_CHECK_EQ(A.size(), 15u);
	BHARAT_CHECK(A == B);
	BHARAT_CHECK(A != C);
	BHARAT_CHECK_EQ(std::set<int>(A.begin(), A.end()).size(), 15u);
	for (int Index : A)
	{
		BHARAT_CHECK(Index >= 0 && Index < 32);
	}
	BHARAT_CHECK_EQ(PickQuizQuestions(5, 15, 1).size(), 5u);
	BHARAT_CHECK(PickQuizQuestions(0, 15, 1).empty());
}

BHARAT_TEST(VehicleRtoRules, QuizNeedsNineOfFifteen)
{
	const FRtoQuizConfig Config;
	std::vector<int> Correct(15, 1);
	std::vector<int> Answers(15, 1);
	for (int Index = 0; Index < 6; ++Index)
	{
		Answers[static_cast<std::size_t>(Index)] = 0;
	}
	FRtoQuizResult Result = ScoreQuiz(Answers, Correct, Config, 300);
	BHARAT_CHECK_EQ(Result.Correct, 9);
	BHARAT_CHECK(Result.bPassed);
	Answers[6] = -1;
	Result = ScoreQuiz(Answers, Correct, Config, 300);
	BHARAT_CHECK_EQ(Result.Correct, 8);
	BHARAT_CHECK_EQ(Result.Answered, 14);
	BHARAT_CHECK(!Result.bPassed);
	Result = ScoreQuiz(Correct, Correct, Config, 700);
	BHARAT_CHECK(Result.bTimedOut);
	BHARAT_CHECK(!Result.bPassed);
}

BHARAT_TEST(VehicleRtoRules, CourseFaults)
{
	FRtoCourseConfig Config;
	Config.MaxMinorFaults = 2;
	FRtoCourseState State;
	State.GateCount = 3;
	PassGate(State, 0, Config);
	RecordFault(State, ERtoFault::ConeTouched, Config);
	RecordFault(State, ERtoFault::FootDown, Config);
	BHARAT_CHECK(State.Outcome == ERtoOutcome::InProgress);
	PassGate(State, 1, Config);
	PassGate(State, 2, Config);
	BHARAT_CHECK(State.Outcome == ERtoOutcome::Passed);

	FRtoCourseState TooMany;
	TooMany.GateCount = 3;
	for (int Index = 0; Index < 3; ++Index)
	{
		RecordFault(TooMany, ERtoFault::RollBack, Config);
	}
	BHARAT_CHECK(TooMany.Outcome == ERtoOutcome::Failed);

	FRtoCourseState Skipped;
	Skipped.GateCount = 3;
	PassGate(Skipped, 1, Config);
	BHARAT_CHECK(Skipped.Outcome == ERtoOutcome::Failed);
	BHARAT_CHECK_EQ(Skipped.FailingFault, static_cast<int>(ERtoFault::MissedGate));

	FRtoCourseState Crash;
	Crash.GateCount = 3;
	RecordFault(Crash, ERtoFault::Collision, Config);
	BHARAT_CHECK(Crash.Outcome == ERtoOutcome::Failed);
	// Nothing changes after the end.
	PassGate(Crash, 0, Config);
	BHARAT_CHECK_EQ(Crash.NextGate, 0);
}

BHARAT_TEST(VehicleRtoRules, StallAndSpeedAndTime)
{
	FRtoCourseConfig Bike;
	Bike.bStallIsCritical = false;
	FRtoCourseState State;
	State.GateCount = 4;
	RecordFault(State, ERtoFault::Stall, Bike);
	BHARAT_CHECK(State.Outcome == ERtoOutcome::InProgress);
	RecordFault(State, ERtoFault::Stall, Bike);
	BHARAT_CHECK(State.Outcome == ERtoOutcome::Failed);

	FRtoCourseConfig Car;
	FRtoCourseState Speeding;
	Speeding.GateCount = 4;
	// Holding 35 km/h for 5 s over a 25 km/h limit: faults at 0 s and 3 s.
	for (int Step = 0; Step < 10; ++Step)
	{
		TickCourse(Speeding, 0.5, 35.0, Car);
	}
	BHARAT_CHECK_EQ(Speeding.MinorFaults, 2);
	FRtoCourseState Slow;
	Slow.GateCount = 4;
	TickCourse(Slow, 241.0, 10.0, Car);
	BHARAT_CHECK(Slow.Outcome == ERtoOutcome::Failed);
	BHARAT_CHECK_EQ(Slow.FailingFault, static_cast<int>(ERtoFault::TimeOut));
}
