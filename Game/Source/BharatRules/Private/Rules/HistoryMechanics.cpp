// Copyright [Working title]. All rights reserved.

#include "Rules/HistoryMechanics.h"

#include <algorithm>
#include <cmath>

namespace bharat::rules::history
{
	namespace
	{
		constexpr double Pi = 3.14159265358979323846;
		constexpr double DegToRad = Pi / 180.0;
	}

	// ---------------------------------------------------------------------------------------------------------------
	// Objective graph

	FObjectiveGraph::FObjectiveGraph(std::vector<FObjectiveNode> InNodes)
		: Nodes(std::move(InNodes))
		, States(Nodes.size(), EObjectiveState::Locked)
	{
		Unlock();
	}

	int FObjectiveGraph::IndexOf(const std::string& Id) const
	{
		for (std::size_t Index = 0; Index < Nodes.size(); ++Index)
		{
			if (Nodes[Index].Id == Id)
			{
				return static_cast<int>(Index);
			}
		}
		return -1;
	}

	void FObjectiveGraph::Unlock()
	{
		for (std::size_t Index = 0; Index < Nodes.size(); ++Index)
		{
			if (States[Index] != EObjectiveState::Locked)
			{
				continue;
			}
			const bool bReady = std::all_of(Nodes[Index].Requires.begin(), Nodes[Index].Requires.end(), [this](const std::string& Required)
			{
				const int RequiredIndex = IndexOf(Required);
				return RequiredIndex >= 0 && States[static_cast<std::size_t>(RequiredIndex)] == EObjectiveState::Complete;
			});
			if (bReady)
			{
				States[Index] = EObjectiveState::Active;
			}
		}
	}

	bool FObjectiveGraph::Complete(const std::string& Id)
	{
		const int Index = IndexOf(Id);
		if (Index < 0 || States[static_cast<std::size_t>(Index)] != EObjectiveState::Active)
		{
			return false;
		}
		States[static_cast<std::size_t>(Index)] = EObjectiveState::Complete;
		Unlock();
		return true;
	}

	EObjectiveState FObjectiveGraph::GetState(const std::string& Id) const
	{
		const int Index = IndexOf(Id);
		return Index < 0 ? EObjectiveState::Locked : States[static_cast<std::size_t>(Index)];
	}

	std::vector<std::string> FObjectiveGraph::GetActive() const
	{
		std::vector<std::string> Active;
		for (std::size_t Index = 0; Index < Nodes.size(); ++Index)
		{
			if (States[Index] == EObjectiveState::Active)
			{
				Active.push_back(Nodes[Index].Id);
			}
		}
		return Active;
	}

	bool FObjectiveGraph::IsMissionComplete() const
	{
		bool bAnyFinal = false;
		for (std::size_t Index = 0; Index < Nodes.size(); ++Index)
		{
			if (Nodes[Index].bFinal)
			{
				bAnyFinal = true;
				if (States[Index] != EObjectiveState::Complete)
				{
					return false;
				}
			}
		}
		return bAnyFinal;
	}

	int FObjectiveGraph::CountCompletedOptional() const
	{
		int Count = 0;
		for (std::size_t Index = 0; Index < Nodes.size(); ++Index)
		{
			Count += (Nodes[Index].bOptional && States[Index] == EObjectiveState::Complete) ? 1 : 0;
		}
		return Count;
	}

	bool FObjectiveGraph::Restore(const std::vector<EObjectiveState>& Saved)
	{
		if (Saved.size() != Nodes.size())
		{
			return false;
		}
		States = Saved;
		Unlock();
		return true;
	}

	// ---------------------------------------------------------------------------------------------------------------
	// Radio

	bool IsAssembled(const FRadioConfig& Config, const FRadioState& State)
	{
		return static_cast<int>(State.InstalledParts.size()) >= Config.PartsRequired;
	}

	bool InstallPart(const FRadioConfig& Config, FRadioState& State, const std::string& PartId)
	{
		if (PartId.empty() || IsAssembled(Config, State)
			|| std::find(State.InstalledParts.begin(), State.InstalledParts.end(), PartId) != State.InstalledParts.end())
		{
			return false;
		}
		State.InstalledParts.push_back(PartId);
		return true;
	}

	bool SetOnAir(const FRadioConfig& Config, FRadioState& State, bool bOn)
	{
		if (bOn && !IsAssembled(Config, State))
		{
			return false;
		}
		if (bOn && !State.bOnAir)
		{
			State.ContinuousOnAirSeconds = 0.0;
		}
		State.bOnAir = bOn;
		if (!bOn)
		{
			State.ContinuousOnAirSeconds = 0.0;
			State.SignalQuality = 0.0;
		}
		return true;
	}

	double SignalQualityFor(const FRadioConfig& Config, double DialM)
	{
		if (Config.ToleranceM <= 0.0)
		{
			return 0.0;
		}
		const double Error = std::fabs(DialM - Config.TargetWavelengthM);
		return std::clamp(1.0 - Error / Config.ToleranceM, 0.0, 1.0);
	}

	int StepBroadcast(const FRadioConfig& Config, FRadioState& State, double DialInputMPerSecond, double DriftNoise, double DeltaSeconds)
	{
		if (DeltaSeconds <= 0.0)
		{
			return 0;
		}
		const double Input = std::clamp(DialInputMPerSecond, -Config.MaxDialRateMPerSecond, Config.MaxDialRateMPerSecond);
		const double Drift = Config.DriftMPerSecond * std::clamp(DriftNoise, -1.0, 1.0);
		State.DialM += (Input + (State.bOnAir ? Drift : 0.0)) * DeltaSeconds;
		if (!State.bOnAir)
		{
			State.SignalQuality = 0.0;
			return 0;
		}
		State.ContinuousOnAirSeconds += DeltaSeconds;
		State.SignalQuality = SignalQualityFor(Config, State.DialM);
		if (State.SignalQuality < Config.MinSignalQuality || Config.SegmentSeconds <= 0.0)
		{
			return 0;
		}
		State.SegmentProgressSeconds += DeltaSeconds;
		int Finished = 0;
		while (State.SegmentProgressSeconds >= Config.SegmentSeconds)
		{
			State.SegmentProgressSeconds -= Config.SegmentSeconds;
			++State.SegmentsDone;
			++Finished;
		}
		return Finished;
	}

	EScheduleStatus CheckSchedule(const FRadioConfig& Config, double NowSeconds, double SlotSeconds)
	{
		if (NowSeconds < SlotSeconds - Config.ScheduleToleranceSeconds)
		{
			return EScheduleStatus::TooEarly;
		}
		if (NowSeconds > SlotSeconds + Config.ScheduleToleranceSeconds)
		{
			return EScheduleStatus::Missed;
		}
		return EScheduleStatus::OnTime;
	}

	// ---------------------------------------------------------------------------------------------------------------
	// Direction finding

	double Distance(const FVec2& A, const FVec2& B)
	{
		return std::hypot(A.X - B.X, A.Y - B.Y);
	}

	double BearingErrorDeg(const FDirectionFindingConfig& Config, double ContinuousOnAirSeconds, double DistanceM)
	{
		const double LockFactor = Config.LockSeconds > 0.0 ? 1.0 / (1.0 + std::max(0.0, ContinuousOnAirSeconds) / Config.LockSeconds) : 1.0;
		const double DistanceFactor = Config.ErrorGrowthDistanceM > 0.0 ? 1.0 + std::max(0.0, DistanceM) / Config.ErrorGrowthDistanceM : 1.0;
		return std::max(Config.MinErrorDeg, Config.BaseErrorDeg * LockFactor) * DistanceFactor;
	}

	FBearing TakeBearing(const FDirectionFindingConfig& Config, const FVec2& Van, const FVec2& Transmitter, double ContinuousOnAirSeconds, double Noise)
	{
		FBearing Bearing;
		Bearing.Origin = Van;
		const double ErrorDeg = BearingErrorDeg(Config, ContinuousOnAirSeconds, Distance(Van, Transmitter));
		Bearing.ErrorRad = ErrorDeg * DegToRad;
		Bearing.AngleRad = std::atan2(Transmitter.Y - Van.Y, Transmitter.X - Van.X) + std::clamp(Noise, -1.0, 1.0) * Bearing.ErrorRad;
		return Bearing;
	}

	bool IntersectBearings(const FBearing& A, const FBearing& B, FVec2& OutPoint)
	{
		const double DxA = std::cos(A.AngleRad);
		const double DyA = std::sin(A.AngleRad);
		const double DxB = std::cos(B.AngleRad);
		const double DyB = std::sin(B.AngleRad);
		const double Denominator = DxA * DyB - DyA * DxB;
		if (std::fabs(Denominator) < 1e-6)
		{
			return false;
		}
		const double Wx = B.Origin.X - A.Origin.X;
		const double Wy = B.Origin.Y - A.Origin.Y;
		const double Ta = (Wx * DyB - Wy * DxB) / Denominator;
		const double Tb = (Wx * DyA - Wy * DxA) / Denominator;
		if (Ta < 0.0 || Tb < 0.0)
		{
			return false;
		}
		OutPoint = {A.Origin.X + Ta * DxA, A.Origin.Y + Ta * DyA};
		return true;
	}

	FFixEstimate EstimateFix(const std::vector<FBearing>& Bearings)
	{
		FFixEstimate Estimate;
		std::vector<FVec2> Crossings;
		std::vector<double> Errors;
		for (std::size_t I = 0; I < Bearings.size(); ++I)
		{
			for (std::size_t J = I + 1; J < Bearings.size(); ++J)
			{
				FVec2 Point;
				if (IntersectBearings(Bearings[I], Bearings[J], Point))
				{
					Crossings.push_back(Point);
					// Positional error of a crossing grows with range times angular error of each bearing.
					const double ErrorI = Distance(Bearings[I].Origin, Point) * std::tan(Bearings[I].ErrorRad);
					const double ErrorJ = Distance(Bearings[J].Origin, Point) * std::tan(Bearings[J].ErrorRad);
					Errors.push_back(std::hypot(ErrorI, ErrorJ));
				}
			}
		}
		if (Crossings.empty())
		{
			return Estimate;
		}
		FVec2 Mean;
		for (const FVec2& Point : Crossings)
		{
			Mean.X += Point.X;
			Mean.Y += Point.Y;
		}
		const double Count = static_cast<double>(Crossings.size());
		Mean.X /= Count;
		Mean.Y /= Count;
		double Spread = 0.0;
		for (const FVec2& Point : Crossings)
		{
			Spread = std::max(Spread, Distance(Point, Mean));
		}
		double MeanError = 0.0;
		for (const double Error : Errors)
		{
			MeanError += Error;
		}
		MeanError /= static_cast<double>(Errors.size());
		// A single crossing (two vans) is never more certain than its error; more vans tighten it.
		Estimate.bValid = true;
		Estimate.Point = Mean;
		Estimate.UncertaintyM = std::max(Spread, MeanError / std::sqrt(Count));
		return Estimate;
	}

	bool IsStationFixed(const FDirectionFindingConfig& Config, const FFixEstimate& Estimate, const FVec2& Transmitter)
	{
		return Estimate.bValid && Estimate.UncertaintyM <= Config.FixRadiusM && Distance(Estimate.Point, Transmitter) <= Config.FixRadiusM;
	}

	FVec2 MoveVanTowards(const FDirectionFindingConfig& Config, const FVec2& Van, const FVec2& Target, double DeltaSeconds)
	{
		const double Remaining = Distance(Van, Target);
		const double Step = Config.VanSpeedMps * std::max(0.0, DeltaSeconds);
		if (Remaining <= Step || Remaining <= 0.0)
		{
			return Target;
		}
		const double Scale = Step / Remaining;
		return {Van.X + (Target.X - Van.X) * Scale, Van.Y + (Target.Y - Van.Y) * Scale};
	}

	// ---------------------------------------------------------------------------------------------------------------
	// Police check suspicion

	bool CanSee(const FStealthConfig& Config, const FStealthObservation& Observation)
	{
		return Observation.bLineOfSight && Observation.DistanceM <= Config.ViewRangeM && std::fabs(Observation.AngleDeg) <= Config.ViewHalfAngleDeg;
	}

	EStealthEvent StepSuspicion(const FStealthConfig& Config, FStealthState& State, const FStealthObservation& Observation, double DeltaSeconds)
	{
		if (DeltaSeconds <= 0.0)
		{
			return EStealthEvent::None;
		}
		const double Before = State.Suspicion;
		if (CanSee(Config, Observation))
		{
			// Closer is more noticeable; contraband shows through poor concealment; a crowd hides you; running draws the eye.
			const double Proximity = 1.0 - std::clamp(Observation.DistanceM / std::max(Config.ViewRangeM, 1e-3), 0.0, 1.0) * 0.5;
			const double Contraband = Config.ContrabandGainPerItem * static_cast<double>(std::max(0, Observation.ContrabandCount))
				* (1.0 - std::clamp(Observation.Concealment, 0.0, 1.0));
			const double Cover = std::min(Config.MaxCrowdCover, Config.CrowdCoverPerPerson * static_cast<double>(std::max(0, Observation.NearbyCrowd)));
			double Gain = (Config.BaseGainPerSecond * Proximity + Contraband) * (1.0 - Cover);
			if (Observation.bRunning)
			{
				Gain *= Config.RunningMultiplier;
			}
			State.Suspicion += Gain * DeltaSeconds;
		}
		else
		{
			State.Suspicion = std::max(0.0, State.Suspicion - Config.DecayPerSecond * DeltaSeconds);
		}

		if (State.Suspicion >= Config.SearchThreshold)
		{
			State.Suspicion = 0.0;
			State.bQuestioned = false;
			return EStealthEvent::Searched;
		}
		if (!State.bQuestioned && Before < Config.QuestionThreshold && State.Suspicion >= Config.QuestionThreshold)
		{
			State.bQuestioned = true;
			return EStealthEvent::Questioned;
		}
		if (State.bQuestioned && State.Suspicion <= 0.0)
		{
			State.bQuestioned = false;
			return EStealthEvent::Cleared;
		}
		return EStealthEvent::None;
	}

	bool SearchFindsContraband(int ContrabandCount, double Concealment, double Roll)
	{
		return ContrabandCount > 0 && Roll >= std::clamp(Concealment, 0.0, 1.0);
	}
}
