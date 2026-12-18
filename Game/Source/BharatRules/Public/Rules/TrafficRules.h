// Copyright [Working title]. All rights reserved.
//
// Traffic rules: deterministic ambient traffic (docs/02_Technical_design.md, "shared seed per map tile and the server
// clock"), signal phases, rush hours, car following, offence detection helpers and challan arithmetic that mirrors
// the backend (docs/01_Game_design.md, "Traffic law"; data/tables/fines.json; DECISIONS.md D-023).

#pragma once

#include "Rules/RulesCommon.h"

#include <cstdint>
#include <vector>

namespace bharat::rules
{
	// ---------------------------------------------------------------------------------------------------------
	// Tiles, seeds and a portable random generator
	// ---------------------------------------------------------------------------------------------------------

	struct FTileCoord
	{
		int X = 0;
		int Y = 0;
		bool operator==(const FTileCoord& Other) const { return X == Other.X && Y == Other.Y; }
	};

	/** Tile containing a world position in metres (floor division, so negative coordinates work). */
	FTileCoord TileForPosition(double XMetres, double YMetres, double TileSizeMetres);

	/** Population epoch for a server time: ambient traffic is regenerated from the seed every EpochSeconds. */
	std::int64_t TrafficEpoch(std::int64_t ServerUnixSeconds, std::int64_t EpochSeconds);

	/** Seed for one tile in one epoch. Identical on every phone and on the server. */
	std::uint64_t TileSeed(std::uint64_t WorldSeed, FTileCoord Tile, std::int64_t Epoch, std::uint32_t Stream);

	/** Small, fast generator (SplitMix64) whose output is the same on every platform and compiler. */
	class FTrafficRng
	{
	public:
		explicit FTrafficRng(std::uint64_t Seed) : State(Seed) {}
		std::uint64_t NextU64();
		/** Uniform in [0, 1). */
		double NextUnit();
		/** Uniform integer in [0, Count). Returns 0 when Count <= 0. */
		int NextIndex(int Count);
		/** Uniform in [Min, Max). */
		double NextRange(double Min, double Max);
		/** Index chosen with probability proportional to Weights[i]; -1 if every weight is 0. */
		int NextWeighted(const std::vector<double>& Weights);

	private:
		std::uint64_t State;
	};

	// ---------------------------------------------------------------------------------------------------------
	// Signals
	// ---------------------------------------------------------------------------------------------------------

	enum class ESignalLight : int
	{
		Green,
		Amber,
		Red
	};

	struct FSignalPlan
	{
		/** Green seconds per approach group, in phase order (two groups for a crossroads with two phases, ...). */
		std::vector<int> GreenSeconds;
		int AmberSeconds = 3;
		int AllRedSeconds = 2;
		/** Pedestrian walk phase at the end of each cycle, all vehicle groups red. 0 for none. */
		int PedestrianSeconds = 0;
	};

	struct FSignalState
	{
		ESignalLight Light = ESignalLight::Red;
		/** Seconds until this group's light changes. */
		double SecondsRemaining = 0.0;
		bool bPedestrianWalk = false;
	};

	/** Seconds in one full cycle of a plan. */
	int SignalCycleSeconds(const FSignalPlan& Plan);

	/**
	 * Light shown to approach group Group at a server time (real seconds, fractional allowed). OffsetSeconds shifts
	 * a junction's cycle so neighbouring junctions can form a green wave. Pure function of time: every phone and the
	 * server agree without sending anything.
	 */
	FSignalState SignalStateAt(const FSignalPlan& Plan, int Group, double ServerSeconds, int OffsetSeconds);

	/** Default offset for a junction without one in the map: a stable hash of its id spread over the cycle. */
	int DefaultSignalOffset(std::uint64_t JunctionHash, int CycleSeconds);

	/** FNV-1a hash of a string id (junction, signal or lane ids from the road graph). */
	std::uint64_t HashId(const char* Text);

	// ---------------------------------------------------------------------------------------------------------
	// Density
	// ---------------------------------------------------------------------------------------------------------

	struct FRushHours
	{
		/** Game-time windows [start, end) in hours; the design names 8-11 and 17-21. */
		int MorningStart = 8;
		int MorningEnd = 11;
		int EveningStart = 17;
		int EveningEnd = 21;
	};

	bool IsRushHour(double GameHour, const FRushHours& Rush);

	struct FDensityInput
	{
		/** Agents per tile at factor 1 (from traffic.json). */
		double BasePerTile = 10.0;
		/** Hour-of-day factor from traffic.json hourly_density. */
		double HourFactor = 1.0;
		/** Zone factor (a bazaar has more people and fewer cars). */
		double ZoneFactor = 1.0;
		/** Rain thins out pedestrians and two-wheelers, slows cars. */
		double WeatherFactor = 1.0;
		/** Lane or footpath length in the tile relative to a typical tile; empty tiles get nobody. */
		double CapacityFactor = 1.0;
	};

	/** Agents to spawn in one tile, before the device cap. */
	int TileAgentCount(const FDensityInput& Input);

	/**
	 * Splits the device's on-screen cap (GetMaxCars / GetMaxNpcs from the graphics tier) across tiles by demand:
	 * returns per-tile counts that never exceed demand and whose sum never exceeds the cap. Tiles nearer the player
	 * come first in the list and win ties.
	 */
	std::vector<int> ApplyDeviceCap(const std::vector<int>& DemandPerTile, int Cap);

	/** Multiplier applied to hourly density in rain of a given intensity (0..1). */
	double RainDensityFactor(double RainIntensity, bool bPedestrians);

	// ---------------------------------------------------------------------------------------------------------
	// Car following (intelligent driver model)
	// ---------------------------------------------------------------------------------------------------------

	struct FIdmParams
	{
		double MaxAccel = 1.5;
		double ComfortDecel = 2.5;
		double MinGapM = 2.0;
		double TimeHeadwayS = 1.2;
		double Exponent = 4.0;
	};

	/**
	 * Acceleration (m/s^2) of a follower at Speed with desired speed DesiredSpeed, given the gap to the leader (or
	 * stop line) and the leader's speed. Gap <= 0 or no leader is handled: pass a large gap for a free road.
	 */
	double IdmAcceleration(double Speed, double DesiredSpeed, double GapM, double LeaderSpeed, const FIdmParams& Params);

	/** Whether an NPC should stop at a light: red always; amber only if it can stop comfortably before the line. */
	bool ShouldStopForLight(ESignalLight Light, double DistanceToLineM, double SpeedMs, double ComfortDecel);

	/** Seconds an NPC waits before reacting to a horn behind it (a little impatience is realistic). */
	double HornReactionDelay(std::uint64_t AgentSeed);

	// ---------------------------------------------------------------------------------------------------------
	// Offence detection helpers (server)
	// ---------------------------------------------------------------------------------------------------------

	/** True when speed is over the zone limit plus tolerance (fines.json speed_limits_kmh.tolerance_kmh). */
	bool IsOverSpeed(double SpeedKmh, double LimitKmh, double ToleranceKmh);

	/**
	 * A vehicle jumped the signal when it crossed the stop line (signed distance went from positive, before the line,
	 * to zero or negative) while its group showed red, or amber and it could easily have stopped. A vehicle already
	 * past the line when the light changed is not an offender.
	 */
	bool IsSignalJump(double PreviousSignedDistanceM, double CurrentSignedDistanceM, ESignalLight Light, double SpeedMs, double ComfortDecel);

	/**
	 * Cosine between a vehicle's direction of travel and a one-way lane's direction. Below -0.5 while moving faster than
	 * walking pace means wrong way.
	 */
	bool IsWrongWay(double HeadingX, double HeadingY, double LaneX, double LaneY, double SpeedKmh);

	/** Two-wheeler occupancy rule: rider plus one pillion. */
	bool IsTripleRiding(int Occupants);

	// ---------------------------------------------------------------------------------------------------------
	// Challans (Nakama is the authority; this mirrors its arithmetic for previews and tests)
	// ---------------------------------------------------------------------------------------------------------

	struct FOffenceRule
	{
		Rupees Fine = 0;
		Rupees RepeatFine = 0;
		bool bSerious = false;
		bool bCourtOnRepeat = false;
		bool bSuspendsLicence = false;
	};

	struct FChallanAmount
	{
		Rupees Amount = 0;
		/** True when the case goes to court instead of an on-the-spot fine (repeat red-signal jumps). */
		bool bCourt = false;
	};

	/** Amount for an offence given how many earlier challans the offender has for the same offence. */
	FChallanAmount ChallanAmount(const FOffenceRule& Rule, int PriorSameOffence);

	struct FLicenceState
	{
		int SeriousCount = 0;
		std::int64_t SuspendedUntilUnix = 0;
	};

	struct FSuspensionConfig
	{
		/** Serious offences that suspend the licence (the design's 3). */
		int SeriousLimit = 3;
		/** Suspension length: one game week = 7 x 14,400 real seconds (D-020). */
		std::int64_t SuspensionSeconds = 7 * 14400;
	};

	/**
	 * Applies one new offence to the licence. A serious offence counts; reaching the limit suspends the licence and
	 * resets the count, and an offence that suspends on its own (drunk driving) suspends at once. Offences while
	 * already suspended extend nothing but still count.
	 */
	FLicenceState ApplyOffenceToLicence(const FLicenceState& Before, const FOffenceRule& Rule, std::int64_t NowUnix, const FSuspensionConfig& Config);

	bool IsLicenceSuspended(const FLicenceState& State, std::int64_t NowUnix);

	/** Due time of a challan: fines.json due_game_days game days after issue. */
	std::int64_t ChallanDueUnix(std::int64_t IssuedUnix, int DueGameDays, std::int64_t RealSecondsPerGameDay = 14400);

	// ---------------------------------------------------------------------------------------------------------
	// Promotion of a local NPC to a networked actor (server validation)
	// ---------------------------------------------------------------------------------------------------------

	struct FPromotionLimits
	{
		double MaxDistanceFromPlayerM = 15.0;
		int MaxPerMinutePerPlayer = 3;
		int MaxAgentsPerTile = 64;
	};

	enum class EPromotionCheck : int
	{
		Ok,
		TooFar,
		RateLimited,
		BadAgent,
		WrongTile
	};

	/**
	 * Server check of a client's "I hit / robbed / saw this NPC" claim: the claimed spot must be near the player's
	 * server-side position and inside the claimed tile (or the tile next to it, for NPCs crossing an edge), the agent
	 * index must be possible for that tile, and the player must be under the rate limit.
	 */
	EPromotionCheck CheckPromotion(double PlayerX, double PlayerY, double ClaimX, double ClaimY, FTileCoord ClaimedTile,
		double TileSizeMetres, int AgentIndex, int RecentPromotions, const FPromotionLimits& Limits);
}
