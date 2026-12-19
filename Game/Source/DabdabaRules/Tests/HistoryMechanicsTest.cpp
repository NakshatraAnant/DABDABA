// Copyright DABDABA. All rights reserved.

#include "DabdabaTest.h"
#include "Rules/HistoryMechanics.h"

using namespace dabdaba::rules::history;

DABDABA_TEST(HistoryMechanics, ObjectiveGraphUnlocksAndCompletes)
{
	FObjectiveGraph Graph({{"a", {}, false, false}, {"b", {"a"}, false, false}, {"opt", {"a"}, false, true}, {"c", {"b"}, true, false}});
	DABDABA_CHECK(Graph.GetState("a") == EObjectiveState::Active);
	DABDABA_CHECK(Graph.GetState("b") == EObjectiveState::Locked);
	DABDABA_CHECK(!Graph.Complete("b"));
	DABDABA_CHECK(Graph.Complete("a"));
	DABDABA_CHECK(!Graph.Complete("a"));
	DABDABA_CHECK_EQ(Graph.GetActive().size(), static_cast<std::size_t>(2));

	const std::vector<EObjectiveState> Checkpoint = Graph.Snapshot();
	DABDABA_CHECK(Graph.Complete("b"));
	DABDABA_CHECK(Graph.Complete("opt"));
	DABDABA_CHECK(Graph.Restore(Checkpoint));
	DABDABA_CHECK(Graph.GetState("b") == EObjectiveState::Active);
	DABDABA_CHECK(Graph.GetState("opt") == EObjectiveState::Active);
	DABDABA_CHECK(!Graph.Restore({}));

	DABDABA_CHECK(Graph.Complete("b"));
	DABDABA_CHECK(Graph.Complete("opt"));
	DABDABA_CHECK(!Graph.IsMissionComplete());
	DABDABA_CHECK(Graph.Complete("c"));
	DABDABA_CHECK(Graph.IsMissionComplete());
	DABDABA_CHECK_EQ(Graph.CountCompletedOptional(), 1);
	DABDABA_CHECK(!Graph.Complete("unknown"));
}

DABDABA_TEST(HistoryMechanics, TransmitterNeedsAllPartsBeforeAir)
{
	const FRadioConfig Config;
	FRadioState State;
	DABDABA_CHECK(!SetOnAir(Config, State, true));
	DABDABA_CHECK(InstallPart(Config, State, "valves"));
	DABDABA_CHECK(!InstallPart(Config, State, "valves"));
	DABDABA_CHECK(!InstallPart(Config, State, ""));
	DABDABA_CHECK(InstallPart(Config, State, "crystal"));
	DABDABA_CHECK(InstallPart(Config, State, "coil"));
	DABDABA_CHECK(!IsAssembled(Config, State));
	DABDABA_CHECK(InstallPart(Config, State, "microphone"));
	DABDABA_CHECK(IsAssembled(Config, State));
	DABDABA_CHECK(!InstallPart(Config, State, "spare"));
	DABDABA_CHECK(SetOnAir(Config, State, true));
	DABDABA_CHECK(State.bOnAir);
}

DABDABA_TEST(HistoryMechanics, BroadcastNeedsTheRightWavelength)
{
	const FRadioConfig Config;
	DABDABA_CHECK_NEAR(SignalQualityFor(Config, 42.34), 1.0, 1e-9);
	DABDABA_CHECK_NEAR(SignalQualityFor(Config, 42.39), 0.5, 1e-9);
	DABDABA_CHECK_NEAR(SignalQualityFor(Config, 41.9), 0.0, 1e-9);

	FRadioState State;
	State.InstalledParts = {"a", "b", "c", "d"};
	SetOnAir(Config, State, true);
	// Off frequency: no progress however long.
	State.DialM = 41.9;
	DABDABA_CHECK_EQ(StepBroadcast(Config, State, 0.0, 0.0, 30.0), 0);
	DABDABA_CHECK_EQ(State.SegmentsDone, 0);
	// Turning the dial is clamped to the max rate: 10 s at the max rate moves 0.5 m.
	StepBroadcast(Config, State, 10.0, 0.0, 10.0);
	DABDABA_CHECK_NEAR(State.DialM, 42.4, 1e-9);
	State.DialM = 42.34;
	// On frequency, no drift: one segment per SegmentSeconds.
	DABDABA_CHECK_EQ(StepBroadcast(Config, State, 0.0, 0.0, Config.SegmentSeconds), 1);
	DABDABA_CHECK_EQ(StepBroadcast(Config, State, 0.0, 0.0, Config.SegmentSeconds * 2.0), 2);
	DABDABA_CHECK_EQ(State.SegmentsDone, 3);
	// Drift pulls it off frequency if the player does nothing.
	for (int Step = 0; Step < 100; ++Step)
	{
		StepBroadcast(Config, State, 0.0, 1.0, 1.0);
	}
	DABDABA_CHECK(State.SignalQuality < Config.MinSignalQuality);
	// Switching off resets the lock time the vans use.
	DABDABA_CHECK(State.ContinuousOnAirSeconds > 0.0);
	SetOnAir(Config, State, false);
	DABDABA_CHECK_NEAR(State.ContinuousOnAirSeconds, 0.0, 1e-9);
	DABDABA_CHECK_EQ(StepBroadcast(Config, State, 0.0, 0.0, -1.0), 0);
}

DABDABA_TEST(HistoryMechanics, BroadcastSchedule)
{
	const FRadioConfig Config;
	DABDABA_CHECK(CheckSchedule(Config, 0.0, 100.0) == EScheduleStatus::TooEarly);
	DABDABA_CHECK(CheckSchedule(Config, 60.0, 100.0) == EScheduleStatus::OnTime);
	DABDABA_CHECK(CheckSchedule(Config, 145.0, 100.0) == EScheduleStatus::OnTime);
	DABDABA_CHECK(CheckSchedule(Config, 146.0, 100.0) == EScheduleStatus::Missed);
}

DABDABA_TEST(HistoryMechanics, BearingsIntersectAtTheTransmitter)
{
	const FDirectionFindingConfig Config;
	const FVec2 Transmitter{500.0, 400.0};
	const FBearing A = TakeBearing(Config, {0.0, 0.0}, Transmitter, 0.0, 0.0);
	const FBearing B = TakeBearing(Config, {1000.0, 0.0}, Transmitter, 0.0, 0.0);
	FVec2 Point;
	DABDABA_CHECK(IntersectBearings(A, B, Point));
	DABDABA_CHECK_NEAR(Point.X, 500.0, 1e-6);
	DABDABA_CHECK_NEAR(Point.Y, 400.0, 1e-6);
	// Parallel bearings never cross; a crossing behind a van is rejected.
	FBearing Parallel = A;
	Parallel.Origin = {0.0, 100.0};
	DABDABA_CHECK(!IntersectBearings(A, Parallel, Point));
	FBearing Away = B;
	Away.AngleRad += 3.14159265358979323846;
	DABDABA_CHECK(!IntersectBearings(A, Away, Point));
}

DABDABA_TEST(HistoryMechanics, ShortBroadcastsAvoidAFix)
{
	const FDirectionFindingConfig Config;
	const FVec2 Transmitter{600.0, 500.0};
	const std::vector<FVec2> Vans = {{0.0, 0.0}, {1400.0, 0.0}, {700.0, 1400.0}};
	const auto Estimate = [&](double OnAir, double Noise)
	{
		std::vector<FBearing> Bearings;
		double Sign = 1.0;
		for (const FVec2& Van : Vans)
		{
			Bearings.push_back(TakeBearing(Config, Van, Transmitter, OnAir, Noise * Sign));
			Sign = -Sign;
		}
		return EstimateFix(Bearings);
	};
	// Just on air, noisy bearings: wide uncertainty, no raid.
	const FFixEstimate Early = Estimate(5.0, 0.8);
	DABDABA_CHECK(Early.bValid);
	DABDABA_CHECK(!IsStationFixed(Config, Early, Transmitter));
	// Error shrinks with time on air and with closer vans.
	DABDABA_CHECK(BearingErrorDeg(Config, 120.0, 500.0) < BearingErrorDeg(Config, 5.0, 500.0));
	DABDABA_CHECK(BearingErrorDeg(Config, 5.0, 200.0) < BearingErrorDeg(Config, 5.0, 2000.0));
	DABDABA_CHECK(BearingErrorDeg(Config, 1e9, 0.0) >= Config.MinErrorDeg);
	// Vans close in on a long transmission: they get a fix.
	std::vector<FBearing> Close;
	for (const FVec2& Van : {FVec2{550.0, 450.0}, FVec2{660.0, 450.0}, FVec2{600.0, 580.0}})
	{
		Close.push_back(TakeBearing(Config, Van, Transmitter, 600.0, 0.1));
	}
	const FFixEstimate Late = EstimateFix(Close);
	DABDABA_CHECK(IsStationFixed(Config, Late, Transmitter));
	// The estimate must actually be on the station: a tight estimate elsewhere is no fix.
	FFixEstimate Wrong = Late;
	Wrong.Point = {Transmitter.X + 500.0, Transmitter.Y};
	DABDABA_CHECK(!IsStationFixed(Config, Wrong, Transmitter));
	DABDABA_CHECK(!EstimateFix({}).bValid);
}

DABDABA_TEST(HistoryMechanics, VansDriveTowardsTheEstimate)
{
	const FDirectionFindingConfig Config;
	const FVec2 Moved = MoveVanTowards(Config, {0.0, 0.0}, {100.0, 0.0}, 2.0);
	DABDABA_CHECK_NEAR(Moved.X, 2.0 * Config.VanSpeedMps, 1e-9);
	const FVec2 Arrived = MoveVanTowards(Config, {0.0, 0.0}, {1.0, 0.0}, 2.0);
	DABDABA_CHECK_NEAR(Arrived.X, 1.0, 1e-9);
}

DABDABA_TEST(HistoryMechanics, PoliceCheckSuspicion)
{
	const FStealthConfig Config;
	FStealthObservation Seen;
	Seen.DistanceM = 5.0;
	Seen.AngleDeg = 10.0;
	DABDABA_CHECK(CanSee(Config, Seen));
	FStealthObservation Behind = Seen;
	Behind.AngleDeg = 120.0;
	DABDABA_CHECK(!CanSee(Config, Behind));
	FStealthObservation Blocked = Seen;
	Blocked.bLineOfSight = false;
	DABDABA_CHECK(!CanSee(Config, Blocked));

	// Carrying badly hidden parts in plain view: questioned, then searched.
	FStealthState State;
	FStealthObservation Carrying = Seen;
	Carrying.ContrabandCount = 4;
	Carrying.Concealment = 0.2;
	bool bQuestioned = false;
	bool bSearched = false;
	for (int Step = 0; Step < 40 && !bSearched; ++Step)
	{
		const EStealthEvent Event = StepSuspicion(Config, State, Carrying, 0.5);
		bQuestioned = bQuestioned || Event == EStealthEvent::Questioned;
		bSearched = Event == EStealthEvent::Searched;
	}
	DABDABA_CHECK(bQuestioned);
	DABDABA_CHECK(bSearched);

	// The same walk through a crowd, hidden well, is slower to raise suspicion; running makes it faster.
	FStealthState Crowd;
	FStealthObservation InCrowd = Carrying;
	InCrowd.NearbyCrowd = 12;
	InCrowd.Concealment = 0.8;
	StepSuspicion(Config, Crowd, InCrowd, 1.0);
	FStealthState Plain;
	StepSuspicion(Config, Plain, Carrying, 1.0);
	DABDABA_CHECK(Crowd.Suspicion < Plain.Suspicion);
	FStealthState Running;
	FStealthObservation Run = Carrying;
	Run.bRunning = true;
	StepSuspicion(Config, Running, Run, 1.0);
	DABDABA_CHECK(Running.Suspicion > Plain.Suspicion);

	// Out of sight, suspicion decays and a questioned player is cleared.
	FStealthState Cooling;
	Cooling.Suspicion = 0.55;
	Cooling.bQuestioned = true;
	EStealthEvent Last = EStealthEvent::None;
	for (int Step = 0; Step < 20 && Last != EStealthEvent::Cleared; ++Step)
	{
		Last = StepSuspicion(Config, Cooling, Behind, 1.0);
	}
	DABDABA_CHECK(Last == EStealthEvent::Cleared);

	// Searches: no parts, nothing found; concealment protects against low rolls only.
	DABDABA_CHECK(!SearchFindsContraband(0, 0.0, 0.99));
	DABDABA_CHECK(!SearchFindsContraband(3, 0.6, 0.5));
	DABDABA_CHECK(SearchFindsContraband(3, 0.6, 0.7));
}
