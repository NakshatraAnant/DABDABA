// Copyright [Working title]. All rights reserved.

#include "BharatTest.h"
#include "Rules/TrafficRules.h"

using namespace bharat::rules;

BHARAT_TEST(TrafficRules, TilesAndEpochs)
{
	BHARAT_CHECK(TileForPosition(10.0, 10.0, 256.0) == (FTileCoord{0, 0}));
	BHARAT_CHECK(TileForPosition(-0.5, 300.0, 256.0) == (FTileCoord{-1, 1}));
	BHARAT_CHECK(TileForPosition(-256.0, -257.0, 256.0) == (FTileCoord{-1, -2}));
	BHARAT_CHECK_EQ(TrafficEpoch(1200, 600), 2);
	BHARAT_CHECK_EQ(TrafficEpoch(1199, 600), 1);
	BHARAT_CHECK_EQ(TrafficEpoch(-1, 600), -1);
}

BHARAT_TEST(TrafficRules, DeterministicTileSeeds)
{
	const std::uint64_t A = TileSeed(42, {3, -7}, 1000, 0);
	BHARAT_CHECK_EQ(A, TileSeed(42, {3, -7}, 1000, 0));
	BHARAT_CHECK(A != TileSeed(42, {3, -7}, 1001, 0));
	BHARAT_CHECK(A != TileSeed(42, {-7, 3}, 1000, 0));
	BHARAT_CHECK(A != TileSeed(43, {3, -7}, 1000, 0));
	BHARAT_CHECK(A != TileSeed(42, {3, -7}, 1000, 1));
	// The generator gives the same sequence for the same seed (every phone agrees).
	FTrafficRng R1(A);
	FTrafficRng R2(A);
	for (int Index = 0; Index < 100; ++Index)
	{
		BHARAT_CHECK_EQ(R1.NextU64(), R2.NextU64());
	}
	// Known value guards against an accidental change of the algorithm, which would desync old and new clients.
	FTrafficRng Fixed(0);
	BHARAT_CHECK_EQ(Fixed.NextU64(), 0xE220A8397B1DCDAFull);
	FTrafficRng Units(7);
	double Sum = 0.0;
	for (int Index = 0; Index < 10000; ++Index)
	{
		const double U = Units.NextUnit();
		BHARAT_CHECK(U >= 0.0 && U < 1.0);
		Sum += U;
	}
	BHARAT_CHECK_NEAR(Sum / 10000.0, 0.5, 0.02);
	FTrafficRng Weighted(11);
	int Hits[3] = {0, 0, 0};
	for (int Index = 0; Index < 3000; ++Index)
	{
		++Hits[Weighted.NextWeighted({1.0, 0.0, 2.0})];
	}
	BHARAT_CHECK_EQ(Hits[1], 0);
	BHARAT_CHECK(Hits[2] > Hits[0]);
	BHARAT_CHECK_EQ(Weighted.NextWeighted({0.0, 0.0}), -1);
	BHARAT_CHECK_EQ(Weighted.NextIndex(0), 0);
}

BHARAT_TEST(TrafficRules, SignalPhasesFromServerTime)
{
	FSignalPlan Plan;
	Plan.GreenSeconds = {30, 20};
	Plan.AmberSeconds = 3;
	Plan.AllRedSeconds = 2;
	Plan.PedestrianSeconds = 10;
	BHARAT_CHECK_EQ(SignalCycleSeconds(Plan), 70);

	BHARAT_CHECK(SignalStateAt(Plan, 0, 0.0, 0).Light == ESignalLight::Green);
	BHARAT_CHECK_NEAR(SignalStateAt(Plan, 0, 0.0, 0).SecondsRemaining, 30.0, 1e-9);
	BHARAT_CHECK(SignalStateAt(Plan, 0, 31.0, 0).Light == ESignalLight::Amber);
	BHARAT_CHECK(SignalStateAt(Plan, 0, 34.0, 0).Light == ESignalLight::Red);
	BHARAT_CHECK(SignalStateAt(Plan, 1, 34.0, 0).Light == ESignalLight::Red); // all-red clearance
	BHARAT_CHECK(SignalStateAt(Plan, 1, 35.0, 0).Light == ESignalLight::Green);
	BHARAT_CHECK(SignalStateAt(Plan, 1, 56.0, 0).Light == ESignalLight::Amber);
	BHARAT_CHECK(SignalStateAt(Plan, 1, 61.0, 0).Light == ESignalLight::Red);
	BHARAT_CHECK(SignalStateAt(Plan, 0, 65.0, 0).bPedestrianWalk);
	BHARAT_CHECK(!SignalStateAt(Plan, 0, 10.0, 0).bPedestrianWalk);
	// Red remaining for group 0 during the pedestrian phase counts to the next cycle.
	BHARAT_CHECK_NEAR(SignalStateAt(Plan, 0, 65.0, 0).SecondsRemaining, 5.0, 1e-9);
	// Never two greens at once, across a whole cycle and at real Unix times.
	for (double T = 1.8e9; T < 1.8e9 + 140.0; T += 0.5)
	{
		const bool G0 = SignalStateAt(Plan, 0, T, 17).Light != ESignalLight::Red;
		const bool G1 = SignalStateAt(Plan, 1, T, 17).Light != ESignalLight::Red;
		BHARAT_CHECK(!(G0 && G1));
	}
	// Offsets shift the cycle; negative times work.
	BHARAT_CHECK(SignalStateAt(Plan, 0, 0.0, 40).Light == ESignalLight::Red);
	BHARAT_CHECK(SignalStateAt(Plan, 0, 0.0, 75).Light == ESignalLight::Green);
	BHARAT_CHECK(SignalStateAt(Plan, 0, -5.0, 0).Light == ESignalLight::Red);
	// Unknown groups are red.
	BHARAT_CHECK(SignalStateAt(Plan, 5, 0.0, 0).Light == ESignalLight::Red);
	const int Offset = DefaultSignalOffset(HashId("J_terminus_1"), 70);
	BHARAT_CHECK(Offset >= 0 && Offset < 70);
	BHARAT_CHECK_EQ(Offset, DefaultSignalOffset(HashId("J_terminus_1"), 70));
	BHARAT_CHECK(HashId("a") != HashId("b"));
}

BHARAT_TEST(TrafficRules, RushHoursAndDensity)
{
	const FRushHours Rush;
	BHARAT_CHECK(IsRushHour(8.0, Rush));
	BHARAT_CHECK(IsRushHour(10.99, Rush));
	BHARAT_CHECK(!IsRushHour(11.0, Rush));
	BHARAT_CHECK(IsRushHour(20.5, Rush));
	BHARAT_CHECK(!IsRushHour(3.0, Rush));
	BHARAT_CHECK(IsRushHour(32.0, Rush)); // wraps

	FDensityInput Input;
	Input.BasePerTile = 10.0;
	Input.HourFactor = 1.6;
	BHARAT_CHECK_EQ(TileAgentCount(Input), 16);
	Input.CapacityFactor = 0.0;
	BHARAT_CHECK_EQ(TileAgentCount(Input), 0);

	const std::vector<int> Capped = ApplyDeviceCap({20, 5, 20}, 25);
	BHARAT_CHECK_EQ(Capped[0] + Capped[1] + Capped[2], 25);
	BHARAT_CHECK_EQ(Capped[1], 5);
	BHARAT_CHECK(Capped[0] >= Capped[2]);
	const std::vector<int> Under = ApplyDeviceCap({3, 4}, 45);
	BHARAT_CHECK_EQ(Under[0], 3);
	BHARAT_CHECK_EQ(Under[1], 4);
	BHARAT_CHECK(RainDensityFactor(1.0, true) < RainDensityFactor(1.0, false));
	BHARAT_CHECK_NEAR(RainDensityFactor(0.0, true), 1.0, 1e-12);
}

BHARAT_TEST(TrafficRules, CarFollowing)
{
	const FIdmParams Params;
	// Free road from standstill: full acceleration.
	BHARAT_CHECK_NEAR(IdmAcceleration(0.0, 14.0, 1e6, 0.0, Params), Params.MaxAccel, 1e-6);
	// At desired speed on a free road: about zero.
	BHARAT_CHECK_NEAR(IdmAcceleration(14.0, 14.0, 1e6, 14.0, Params), 0.0, 1e-3);
	// Closing on a stopped car brakes.
	BHARAT_CHECK(IdmAcceleration(14.0, 14.0, 20.0, 0.0, Params) < -2.0);
	// Never beyond the physical limit.
	BHARAT_CHECK(IdmAcceleration(20.0, 14.0, 0.0, 0.0, Params) >= -9.0);
	BHARAT_CHECK(ShouldStopForLight(ESignalLight::Red, 30.0, 10.0, 2.5));
	BHARAT_CHECK(!ShouldStopForLight(ESignalLight::Red, -1.0, 10.0, 2.5));
	BHARAT_CHECK(!ShouldStopForLight(ESignalLight::Amber, 5.0, 14.0, 2.5));
	BHARAT_CHECK(ShouldStopForLight(ESignalLight::Amber, 60.0, 14.0, 2.5));
	const double Delay = HornReactionDelay(99);
	BHARAT_CHECK(Delay >= 0.3 && Delay <= 1.5);
}

BHARAT_TEST(TrafficRules, OffenceDetection)
{
	BHARAT_CHECK(!IsOverSpeed(54.0, 50.0, 5.0));
	BHARAT_CHECK(IsOverSpeed(56.0, 50.0, 5.0));
	BHARAT_CHECK(IsOverSpeed(26.0, 20.0, 5.0)); // bazaar lanes
	BHARAT_CHECK(!IsOverSpeed(200.0, 0.0, 5.0)); // no limit known
	BHARAT_CHECK(IsSignalJump(2.0, -0.5, ESignalLight::Red, 10.0, 2.5));
	BHARAT_CHECK(!IsSignalJump(-1.0, -3.0, ESignalLight::Red, 10.0, 2.5)); // already past the line
	BHARAT_CHECK(!IsSignalJump(2.0, -0.5, ESignalLight::Green, 10.0, 2.5));
	BHARAT_CHECK(!IsSignalJump(2.0, -0.5, ESignalLight::Amber, 10.0, 2.5));
	BHARAT_CHECK(IsSignalJump(80.0, -0.5, ESignalLight::Amber, 10.0, 2.5));
	BHARAT_CHECK(IsWrongWay(-1.0, 0.0, 1.0, 0.0, 30.0));
	BHARAT_CHECK(!IsWrongWay(1.0, 0.1, 1.0, 0.0, 30.0));
	BHARAT_CHECK(!IsWrongWay(-1.0, 0.0, 1.0, 0.0, 3.0)); // pushing a bike backwards
	BHARAT_CHECK(!IsTripleRiding(2));
	BHARAT_CHECK(IsTripleRiding(3));
}

BHARAT_TEST(TrafficRules, ChallansRepeatsAndCourt)
{
	const FOffenceRule RedSignal{500, 500, true, true, false};
	BHARAT_CHECK_EQ(ChallanAmount(RedSignal, 0).Amount, 500);
	BHARAT_CHECK(!ChallanAmount(RedSignal, 0).bCourt);
	BHARAT_CHECK(ChallanAmount(RedSignal, 1).bCourt);
	const FOffenceRule Overspeed{1000, 2000, true, false, false};
	BHARAT_CHECK_EQ(ChallanAmount(Overspeed, 0).Amount, 1000);
	BHARAT_CHECK_EQ(ChallanAmount(Overspeed, 3).Amount, 2000);
	const FOffenceRule Helmet{1000, 0, false, false, false};
	BHARAT_CHECK_EQ(ChallanAmount(Helmet, 2).Amount, 1000);
	BHARAT_CHECK_EQ(ChallanDueUnix(1000, 7), 1000 + 7 * 14400);
}

BHARAT_TEST(TrafficRules, ThreeSeriousOffencesSuspendForAGameWeek)
{
	const FSuspensionConfig Config;
	const FOffenceRule Serious{1000, 2000, true, false, false};
	const FOffenceRule Minor{1000, 1000, false, false, false};
	const FOffenceRule Drunk{10000, 15000, true, false, true};
	FLicenceState State;
	State = ApplyOffenceToLicence(State, Serious, 100, Config);
	State = ApplyOffenceToLicence(State, Minor, 200, Config);
	State = ApplyOffenceToLicence(State, Serious, 300, Config);
	BHARAT_CHECK_EQ(State.SeriousCount, 2);
	BHARAT_CHECK(!IsLicenceSuspended(State, 300));
	State = ApplyOffenceToLicence(State, Serious, 400, Config);
	BHARAT_CHECK(IsLicenceSuspended(State, 400));
	BHARAT_CHECK_EQ(State.SuspendedUntilUnix, 400 + 7 * 14400);
	BHARAT_CHECK_EQ(State.SeriousCount, 0);
	BHARAT_CHECK(!IsLicenceSuspended(State, 400 + 7 * 14400));
	// Drunk driving suspends on its own.
	FLicenceState Fresh;
	Fresh = ApplyOffenceToLicence(Fresh, Drunk, 1000, Config);
	BHARAT_CHECK(IsLicenceSuspended(Fresh, 1001));
	// Offences while suspended do not extend it.
	const std::int64_t Until = Fresh.SuspendedUntilUnix;
	Fresh = ApplyOffenceToLicence(Fresh, Drunk, 2000, Config);
	BHARAT_CHECK_EQ(Fresh.SuspendedUntilUnix, Until);
}

BHARAT_TEST(TrafficRules, PromotionChecks)
{
	const FPromotionLimits Limits;
	BHARAT_CHECK(CheckPromotion(100, 100, 105, 100, {0, 0}, 256, 3, 0, Limits) == EPromotionCheck::Ok);
	BHARAT_CHECK(CheckPromotion(100, 100, 150, 100, {0, 0}, 256, 3, 0, Limits) == EPromotionCheck::TooFar);
	BHARAT_CHECK(CheckPromotion(100, 100, 105, 100, {0, 0}, 256, 3, 3, Limits) == EPromotionCheck::RateLimited);
	BHARAT_CHECK(CheckPromotion(100, 100, 105, 100, {0, 0}, 256, 64, 0, Limits) == EPromotionCheck::BadAgent);
	BHARAT_CHECK(CheckPromotion(100, 100, 105, 100, {5, 5}, 256, 3, 0, Limits) == EPromotionCheck::WrongTile);
	// An NPC that just crossed into the neighbouring tile is still accepted.
	BHARAT_CHECK(CheckPromotion(254, 100, 258, 100, {0, 0}, 256, 3, 0, Limits) == EPromotionCheck::Ok);
}
