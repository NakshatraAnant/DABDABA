// Copyright [Working title]. All rights reserved.

#include "Rules/TrafficRules.h"

#include <algorithm>
#include <cstdlib>

namespace bharat::rules
{
	namespace
	{
		std::int64_t FloorDiv64(std::int64_t A, std::int64_t B)
		{
			const std::int64_t Q = A / B;
			return (A % B != 0 && ((A < 0) != (B < 0))) ? Q - 1 : Q;
		}

		std::uint64_t Mix(std::uint64_t Z)
		{
			Z = (Z ^ (Z >> 30)) * 0xBF58476D1CE4E5B9ull;
			Z = (Z ^ (Z >> 27)) * 0x94D049BB133111EBull;
			return Z ^ (Z >> 31);
		}
	}

	FTileCoord TileForPosition(double XMetres, double YMetres, double TileSizeMetres)
	{
		const double Size = TileSizeMetres > 0.0 ? TileSizeMetres : 256.0;
		return {static_cast<int>(std::floor(XMetres / Size)), static_cast<int>(std::floor(YMetres / Size))};
	}

	std::int64_t TrafficEpoch(std::int64_t ServerUnixSeconds, std::int64_t EpochSeconds)
	{
		return FloorDiv64(ServerUnixSeconds, EpochSeconds > 0 ? EpochSeconds : 600);
	}

	std::uint64_t TileSeed(std::uint64_t WorldSeed, FTileCoord Tile, std::int64_t Epoch, std::uint32_t Stream)
	{
		std::uint64_t H = Mix(WorldSeed + 0x9E3779B97F4A7C15ull);
		H = Mix(H ^ (static_cast<std::uint64_t>(static_cast<std::uint32_t>(Tile.X)) * 0x100000001B3ull));
		H = Mix(H ^ (static_cast<std::uint64_t>(static_cast<std::uint32_t>(Tile.Y)) * 0xC2B2AE3D27D4EB4Full));
		H = Mix(H ^ static_cast<std::uint64_t>(Epoch));
		return Mix(H ^ (static_cast<std::uint64_t>(Stream) << 32));
	}

	std::uint64_t FTrafficRng::NextU64()
	{
		State += 0x9E3779B97F4A7C15ull;
		return Mix(State);
	}

	double FTrafficRng::NextUnit()
	{
		return static_cast<double>(NextU64() >> 11) * (1.0 / 9007199254740992.0);
	}

	int FTrafficRng::NextIndex(int Count)
	{
		if (Count <= 0)
		{
			return 0;
		}
		return static_cast<int>(NextU64() % static_cast<std::uint64_t>(Count));
	}

	double FTrafficRng::NextRange(double Min, double Max)
	{
		return Min + (Max - Min) * NextUnit();
	}

	int FTrafficRng::NextWeighted(const std::vector<double>& Weights)
	{
		double Total = 0.0;
		for (double Weight : Weights)
		{
			Total += std::max(Weight, 0.0);
		}
		if (Total <= 0.0)
		{
			return -1;
		}
		double Pick = NextUnit() * Total;
		for (std::size_t Index = 0; Index < Weights.size(); ++Index)
		{
			const double Weight = std::max(Weights[Index], 0.0);
			if (Pick < Weight)
			{
				return static_cast<int>(Index);
			}
			Pick -= Weight;
		}
		for (std::size_t Index = Weights.size(); Index > 0; --Index)
		{
			if (Weights[Index - 1] > 0.0)
			{
				return static_cast<int>(Index - 1);
			}
		}
		return -1;
	}

	int SignalCycleSeconds(const FSignalPlan& Plan)
	{
		int Cycle = std::max(Plan.PedestrianSeconds, 0);
		for (int Green : Plan.GreenSeconds)
		{
			Cycle += std::max(Green, 1) + std::max(Plan.AmberSeconds, 0) + std::max(Plan.AllRedSeconds, 0);
		}
		return std::max(Cycle, 1);
	}

	FSignalState SignalStateAt(const FSignalPlan& Plan, int Group, double ServerSeconds, int OffsetSeconds)
	{
		FSignalState State;
		const int Cycle = SignalCycleSeconds(Plan);
		const double CycleD = static_cast<double>(Cycle);
		double T = std::fmod(ServerSeconds + static_cast<double>(OffsetSeconds), CycleD);
		if (T < 0.0)
		{
			T += CycleD;
		}
		const int Pedestrian = std::max(Plan.PedestrianSeconds, 0);
		State.bPedestrianWalk = Pedestrian > 0 && T >= CycleD - static_cast<double>(Pedestrian);
		if (Plan.GreenSeconds.empty() || Group < 0 || Group >= static_cast<int>(Plan.GreenSeconds.size()))
		{
			// A group the plan does not know stays red (fail safe), and so does a plan with no phases.
			State.Light = ESignalLight::Red;
			State.SecondsRemaining = CycleD - T;
			return State;
		}

		const int Amber = std::max(Plan.AmberSeconds, 0);
		const int AllRed = std::max(Plan.AllRedSeconds, 0);
		double Start = 0.0;
		for (int Index = 0; Index < Group; ++Index)
		{
			Start += static_cast<double>(std::max(Plan.GreenSeconds[static_cast<std::size_t>(Index)], 1) + Amber + AllRed);
		}
		const double Green = static_cast<double>(std::max(Plan.GreenSeconds[static_cast<std::size_t>(Group)], 1));
		if (T >= Start && T < Start + Green)
		{
			State.Light = ESignalLight::Green;
			State.SecondsRemaining = Start + Green - T;
		}
		else if (T >= Start + Green && T < Start + Green + static_cast<double>(Amber))
		{
			State.Light = ESignalLight::Amber;
			State.SecondsRemaining = Start + Green + static_cast<double>(Amber) - T;
		}
		else
		{
			State.Light = ESignalLight::Red;
			State.SecondsRemaining = T < Start ? Start - T : CycleD - T + Start;
		}
		return State;
	}

	int DefaultSignalOffset(std::uint64_t JunctionHash, int CycleSeconds)
	{
		return CycleSeconds > 0 ? static_cast<int>(Mix(JunctionHash) % static_cast<std::uint64_t>(CycleSeconds)) : 0;
	}

	std::uint64_t HashId(const char* Text)
	{
		std::uint64_t Hash = 0xCBF29CE484222325ull;
		for (const char* Cursor = Text; Cursor && *Cursor; ++Cursor)
		{
			Hash ^= static_cast<unsigned char>(*Cursor);
			Hash *= 0x100000001B3ull;
		}
		return Hash;
	}

	bool IsRushHour(double GameHour, const FRushHours& Rush)
	{
		const double H = std::fmod(std::fmod(GameHour, 24.0) + 24.0, 24.0);
		return (H >= Rush.MorningStart && H < Rush.MorningEnd) || (H >= Rush.EveningStart && H < Rush.EveningEnd);
	}

	int TileAgentCount(const FDensityInput& Input)
	{
		const double Count = Input.BasePerTile * std::max(Input.HourFactor, 0.0) * std::max(Input.ZoneFactor, 0.0)
			* std::max(Input.WeatherFactor, 0.0) * std::max(Input.CapacityFactor, 0.0);
		return static_cast<int>(std::floor(Count + 0.5));
	}

	std::vector<int> ApplyDeviceCap(const std::vector<int>& DemandPerTile, int Cap)
	{
		std::vector<int> Out(DemandPerTile.size(), 0);
		int Remaining = std::max(Cap, 0);
		bool bProgress = true;
		// Round-robin water filling: every tile gets one agent per pass until demand or the cap runs out, so a
		// crowded tile cannot starve the tile the player is standing in.
		while (Remaining > 0 && bProgress)
		{
			bProgress = false;
			for (std::size_t Index = 0; Index < DemandPerTile.size() && Remaining > 0; ++Index)
			{
				if (Out[Index] < DemandPerTile[Index])
				{
					++Out[Index];
					--Remaining;
					bProgress = true;
				}
			}
		}
		return Out;
	}

	double RainDensityFactor(double RainIntensity, bool bPedestrians)
	{
		const double Rain = Clamp(RainIntensity, 0.0, 1.0);
		return bPedestrians ? 1.0 - 0.6 * Rain : 1.0 - 0.15 * Rain;
	}

	double IdmAcceleration(double Speed, double DesiredSpeed, double GapM, double LeaderSpeed, const FIdmParams& Params)
	{
		const double V = std::max(Speed, 0.0);
		const double V0 = std::max(DesiredSpeed, 0.1);
		const double Gap = std::max(GapM, 0.1);
		const double DeltaV = V - LeaderSpeed;
		const double DesiredGap = Params.MinGapM + std::max(0.0, V * Params.TimeHeadwayS + V * DeltaV / (2.0 * std::sqrt(Params.MaxAccel * Params.ComfortDecel)));
		const double Free = 1.0 - std::pow(V / V0, Params.Exponent);
		const double Interaction = (DesiredGap / Gap) * (DesiredGap / Gap);
		return Clamp(Params.MaxAccel * (Free - Interaction), -9.0, Params.MaxAccel);
	}

	bool ShouldStopForLight(ESignalLight Light, double DistanceToLineM, double SpeedMs, double ComfortDecel)
	{
		if (DistanceToLineM < 0.0 || Light == ESignalLight::Green)
		{
			return false;
		}
		if (Light == ESignalLight::Red)
		{
			return true;
		}
		const double StoppingDistance = SpeedMs * SpeedMs / (2.0 * std::max(ComfortDecel, 0.5));
		return DistanceToLineM >= StoppingDistance;
	}

	double HornReactionDelay(std::uint64_t AgentSeed)
	{
		FTrafficRng Rng(AgentSeed);
		return 0.3 + 1.2 * Rng.NextUnit();
	}

	bool IsOverSpeed(double SpeedKmh, double LimitKmh, double ToleranceKmh)
	{
		return LimitKmh > 0.0 && SpeedKmh > LimitKmh + std::max(ToleranceKmh, 0.0);
	}

	bool IsSignalJump(double PreviousSignedDistanceM, double CurrentSignedDistanceM, ESignalLight Light, double SpeedMs, double ComfortDecel)
	{
		const bool bCrossed = PreviousSignedDistanceM > 0.0 && CurrentSignedDistanceM <= 0.0;
		if (!bCrossed)
		{
			return false;
		}
		if (Light == ESignalLight::Red)
		{
			return true;
		}
		if (Light == ESignalLight::Amber)
		{
			// Amber means stop if you safely can: jumping it from far back is an offence, from the line is not.
			return PreviousSignedDistanceM >= 1.5 * SpeedMs * SpeedMs / (2.0 * std::max(ComfortDecel, 0.5)) + 5.0;
		}
		return false;
	}

	bool IsWrongWay(double HeadingX, double HeadingY, double LaneX, double LaneY, double SpeedKmh)
	{
		const double HeadingLength = std::sqrt(HeadingX * HeadingX + HeadingY * HeadingY);
		const double LaneLength = std::sqrt(LaneX * LaneX + LaneY * LaneY);
		if (HeadingLength <= 0.0 || LaneLength <= 0.0 || SpeedKmh < 6.0)
		{
			return false;
		}
		return (HeadingX * LaneX + HeadingY * LaneY) / (HeadingLength * LaneLength) < -0.5;
	}

	bool IsTripleRiding(int Occupants)
	{
		return Occupants > 2;
	}

	FChallanAmount ChallanAmount(const FOffenceRule& Rule, int PriorSameOffence)
	{
		FChallanAmount Out;
		if (PriorSameOffence <= 0)
		{
			Out.Amount = Rule.Fine;
			return Out;
		}
		Out.Amount = Rule.RepeatFine > 0 ? Rule.RepeatFine : Rule.Fine;
		Out.bCourt = Rule.bCourtOnRepeat;
		return Out;
	}

	FLicenceState ApplyOffenceToLicence(const FLicenceState& Before, const FOffenceRule& Rule, std::int64_t NowUnix, const FSuspensionConfig& Config)
	{
		FLicenceState After = Before;
		if (Rule.bSerious)
		{
			++After.SeriousCount;
		}
		if (IsLicenceSuspended(Before, NowUnix))
		{
			return After;
		}
		if (Rule.bSuspendsLicence || After.SeriousCount >= Config.SeriousLimit)
		{
			After.SuspendedUntilUnix = NowUnix + Config.SuspensionSeconds;
			After.SeriousCount = 0;
		}
		return After;
	}

	bool IsLicenceSuspended(const FLicenceState& State, std::int64_t NowUnix)
	{
		return NowUnix < State.SuspendedUntilUnix;
	}

	std::int64_t ChallanDueUnix(std::int64_t IssuedUnix, int DueGameDays, std::int64_t RealSecondsPerGameDay)
	{
		return IssuedUnix + static_cast<std::int64_t>(std::max(DueGameDays, 0)) * std::max<std::int64_t>(RealSecondsPerGameDay, 1);
	}

	EPromotionCheck CheckPromotion(double PlayerX, double PlayerY, double ClaimX, double ClaimY, FTileCoord ClaimedTile,
		double TileSizeMetres, int AgentIndex, int RecentPromotions, const FPromotionLimits& Limits)
	{
		if (AgentIndex < 0 || AgentIndex >= Limits.MaxAgentsPerTile)
		{
			return EPromotionCheck::BadAgent;
		}
		if (RecentPromotions >= Limits.MaxPerMinutePerPlayer)
		{
			return EPromotionCheck::RateLimited;
		}
		const double Dx = ClaimX - PlayerX;
		const double Dy = ClaimY - PlayerY;
		if (std::sqrt(Dx * Dx + Dy * Dy) > Limits.MaxDistanceFromPlayerM)
		{
			return EPromotionCheck::TooFar;
		}
		const FTileCoord Actual = TileForPosition(ClaimX, ClaimY, TileSizeMetres);
		if (std::abs(Actual.X - ClaimedTile.X) > 1 || std::abs(Actual.Y - ClaimedTile.Y) > 1)
		{
			return EPromotionCheck::WrongTile;
		}
		return EPromotionCheck::Ok;
	}
}
