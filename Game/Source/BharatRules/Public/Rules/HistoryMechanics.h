// Copyright [Working title]. All rights reserved.
//
// Engine-free mechanics of history missions: the objective graph with checkpoints, the secret-radio broadcast minigame,
// police direction-finding (triangulation by detection vans) and police-check suspicion. Tunable numbers come from
// data/tables/history_missions.json (mechanics block) through the config structs; the defaults equal the Quit India row.
// Randomness is passed in by the caller (the server), so every function here is deterministic and testable.

#pragma once

#include <string>
#include <vector>

namespace bharat::rules::history
{
	// ---------------------------------------------------------------------------------------------------------------
	// Objective graph.

	enum class EObjectiveState : int
	{
		Locked,
		Active,
		Complete
	};

	struct FObjectiveNode
	{
		std::string Id;
		std::vector<std::string> Requires;
		bool bFinal = false;
		bool bOptional = false;
	};

	/** Objectives unlock when all their prerequisites are complete. The mission is complete when every final objective is. */
	class FObjectiveGraph
	{
	public:
		FObjectiveGraph() = default;
		explicit FObjectiveGraph(std::vector<FObjectiveNode> InNodes);

		/** Completes an active objective. Returns false if it is unknown, locked or already complete. */
		bool Complete(const std::string& Id);

		EObjectiveState GetState(const std::string& Id) const;
		std::vector<std::string> GetActive() const;
		bool IsMissionComplete() const;
		int CountCompletedOptional() const;
		int Num() const { return static_cast<int>(Nodes.size()); }
		const std::vector<FObjectiveNode>& GetNodes() const { return Nodes; }

		/** Checkpoints save and restore the state of every objective. */
		std::vector<EObjectiveState> Snapshot() const { return States; }
		bool Restore(const std::vector<EObjectiveState>& Saved);

	private:
		int IndexOf(const std::string& Id) const;
		void Unlock();

		std::vector<FObjectiveNode> Nodes;
		std::vector<EObjectiveState> States;
	};

	// ---------------------------------------------------------------------------------------------------------------
	// Secret radio: assembly and broadcast.

	struct FRadioConfig
	{
		/** The Congress Radio announced itself on 42.34 metres (Usha Thakkar, "Congress Radio", 2021). */
		double TargetWavelengthM = 42.34;
		/** Off-tune error at which signal quality falls to zero. */
		double ToleranceM = 0.10;
		/** How fast the home-built transmitter drifts off frequency, metres per second at full noise. */
		double DriftMPerSecond = 0.015;
		/** Largest dial change the player can make in one second (server clamps client input to this). */
		double MaxDialRateMPerSecond = 0.05;
		/** Signal quality needed for a bulletin segment to progress. */
		double MinSignalQuality = 0.6;
		/** Seconds of good signal per bulletin segment. */
		double SegmentSeconds = 20.0;
		/** Parts needed to assemble the transmitter. */
		int PartsRequired = 4;
		/** A scheduled broadcast may start this many seconds before or after its slot. */
		double ScheduleToleranceSeconds = 45.0;
	};

	struct FRadioState
	{
		std::vector<std::string> InstalledParts;
		double DialM = 41.9;
		bool bOnAir = false;
		double SignalQuality = 0.0;
		double SegmentProgressSeconds = 0.0;
		int SegmentsDone = 0;
		/** Continuous seconds on air since last switched on: what the direction-finders lock on to. */
		double ContinuousOnAirSeconds = 0.0;
	};

	bool IsAssembled(const FRadioConfig& Config, const FRadioState& State);

	/** Installs a carried part. False if already installed, empty, or the set is complete. */
	bool InstallPart(const FRadioConfig& Config, FRadioState& State, const std::string& PartId);

	/** Switches the transmitter on or off. It cannot go on air before it is assembled. */
	bool SetOnAir(const FRadioConfig& Config, FRadioState& State, bool bOn);

	/** Signal quality 0..1 from the dial error. */
	double SignalQualityFor(const FRadioConfig& Config, double DialM);

	/**
	 * Advances the broadcast by DeltaSeconds. DialInputMPerSecond is the player's turning (clamped to the max rate);
	 * DriftNoise in [-1, 1] comes from the server's random stream. Returns the number of segments finished this step.
	 */
	int StepBroadcast(const FRadioConfig& Config, FRadioState& State, double DialInputMPerSecond, double DriftNoise, double DeltaSeconds);

	enum class EScheduleStatus : int
	{
		TooEarly,
		OnTime,
		Missed
	};

	EScheduleStatus CheckSchedule(const FRadioConfig& Config, double NowSeconds, double SlotSeconds);

	// ---------------------------------------------------------------------------------------------------------------
	// Direction finding (detection vans).

	struct FVec2
	{
		double X = 0.0;
		double Y = 0.0;
	};

	double Distance(const FVec2& A, const FVec2& B);

	struct FDirectionFindingConfig
	{
		/** Bearing error in degrees when the transmitter has just come on air. */
		double BaseErrorDeg = 12.0;
		/** Error never falls below this however long the station stays on air. */
		double MinErrorDeg = 1.5;
		/** Seconds on air that halve the base error. */
		double LockSeconds = 40.0;
		/** Error grows by 100% at this distance (metres) from the van. */
		double ErrorGrowthDistanceM = 1500.0;
		/** The station is "fixed" (raid) when the estimate's uncertainty and its miss are both below this radius. */
		double FixRadiusM = 60.0;
		/** Vans take a new bearing this often while the station is on air. */
		double BearingIntervalSeconds = 6.0;
		/** Number of vans in the city. */
		int VanCount = 3;
		/** Van speed in metres per second when driving towards the estimate. */
		double VanSpeedMps = 7.0;
	};

	struct FBearing
	{
		FVec2 Origin;
		/** Radians from +X, counter-clockwise. */
		double AngleRad = 0.0;
		/** One-sigma error of this bearing in radians. */
		double ErrorRad = 0.0;
	};

	double BearingErrorDeg(const FDirectionFindingConfig& Config, double ContinuousOnAirSeconds, double DistanceM);

	/** A bearing from Van to Transmitter with an error scaled by Noise in [-1, 1]. */
	FBearing TakeBearing(const FDirectionFindingConfig& Config, const FVec2& Van, const FVec2& Transmitter, double ContinuousOnAirSeconds, double Noise);

	/** Intersection of two bearing rays. False if (nearly) parallel or the crossing lies behind either van. */
	bool IntersectBearings(const FBearing& A, const FBearing& B, FVec2& OutPoint);

	struct FFixEstimate
	{
		bool bValid = false;
		FVec2 Point;
		/** Radius (metres) within which the police believe the station is. */
		double UncertaintyM = 0.0;
	};

	/** Combines the latest bearing of each van: mean of pairwise crossings, uncertainty from their spread and errors. */
	FFixEstimate EstimateFix(const std::vector<FBearing>& Bearings);

	/** The raid happens when the estimate is tight and actually on the station. */
	bool IsStationFixed(const FDirectionFindingConfig& Config, const FFixEstimate& Estimate, const FVec2& Transmitter);

	/** Moves a van towards a target at the configured speed; returns the new position. */
	FVec2 MoveVanTowards(const FDirectionFindingConfig& Config, const FVec2& Van, const FVec2& Target, double DeltaSeconds);

	// ---------------------------------------------------------------------------------------------------------------
	// Police check suspicion (stealth without violence).

	struct FStealthConfig
	{
		double ViewRangeM = 18.0;
		double ViewHalfAngleDeg = 55.0;
		double BaseGainPerSecond = 0.12;
		double ContrabandGainPerItem = 0.08;
		double RunningMultiplier = 2.5;
		double CrowdCoverPerPerson = 0.07;
		double MaxCrowdCover = 0.6;
		double DecayPerSecond = 0.08;
		double QuestionThreshold = 0.5;
		double SearchThreshold = 1.0;
	};

	struct FStealthObservation
	{
		double DistanceM = 0.0;
		/** Angle between the constable's facing and the direction to the player. */
		double AngleDeg = 0.0;
		bool bLineOfSight = true;
		bool bRunning = false;
		int ContrabandCount = 0;
		/** 0..1 from how the parts are hidden (tiffin carrier, vegetable basket, newspaper bundle). */
		double Concealment = 0.0;
		int NearbyCrowd = 0;
	};

	struct FStealthState
	{
		double Suspicion = 0.0;
		bool bQuestioned = false;
	};

	enum class EStealthEvent : int
	{
		None,
		Questioned,
		Searched,
		Cleared
	};

	bool CanSee(const FStealthConfig& Config, const FStealthObservation& Observation);

	EStealthEvent StepSuspicion(const FStealthConfig& Config, FStealthState& State, const FStealthObservation& Observation, double DeltaSeconds);

	/** A search finds hidden parts unless the server's roll in [0, 1) falls below the concealment. No parts, nothing found. */
	bool SearchFindsContraband(int ContrabandCount, double Concealment, double Roll);
}
