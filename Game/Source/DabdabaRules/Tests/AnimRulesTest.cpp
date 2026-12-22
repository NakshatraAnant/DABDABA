// Copyright DABDABA. All rights reserved.

#include "DabdabaTest.h"
#include "Rules/AnimRules.h"

using namespace dabdaba::rules::anim;

DABDABA_TEST(AnimRules, SpringNeverOvershootsAndConverges)
{
	FSpring S{0.0, 0.0};
	double Last = 0.0;
	for (int I = 0; I < 60; ++I)
	{
		S = StepSpring(S, 10.0, 0.2, 1.0 / 30.0);
		DABDABA_CHECK(S.Value <= 10.0 + 1e-9);
		DABDABA_CHECK(S.Value >= Last - 1e-9);
		Last = S.Value;
	}
	DABDABA_CHECK_NEAR(S.Value, 10.0, 0.01);
	// Half-life: from rest, after one half-life the gap is roughly halved (a little more because it starts still).
	FSpring H = StepSpring({0.0, 0.0}, 1.0, 0.5, 0.5);
	DABDABA_CHECK(H.Value > 0.3 && H.Value < 0.6);
	// Frame-rate independent: one big step equals many small ones.
	FSpring Big = StepSpring({0.0, 0.0}, 1.0, 0.3, 0.2);
	FSpring Small{0.0, 0.0};
	for (int I = 0; I < 20; ++I) Small = StepSpring(Small, 1.0, 0.3, 0.01);
	DABDABA_CHECK_NEAR(Big.Value, Small.Value, 1e-9);
	DABDABA_CHECK_NEAR(StepSpring({3.0, 1.0}, 7.0, 0.0, 0.1).Value, 7.0, 1e-12);
}

DABDABA_TEST(AnimRules, BouncySpringOvershootsThenSettles)
{
	FSpring S{0.0, 0.0};
	double Peak = 0.0;
	for (int I = 0; I < 90; ++I)
	{
		S = StepBouncySpring(S, 1.0, 2.0, 0.3, 1.0 / 30.0);
		Peak = std::max(Peak, S.Value);
	}
	DABDABA_CHECK(Peak > 1.05);
	DABDABA_CHECK_NEAR(S.Value, 1.0, 0.02);
}

DABDABA_TEST(AnimRules, GaitHasHysteresis)
{
	DABDABA_CHECK(PickGait(0.0, EGait::Idle, 1.0) == EGait::Idle);
	DABDABA_CHECK(PickGait(12.0, EGait::Idle, 1.0) == EGait::Idle); // inside the band
	DABDABA_CHECK(PickGait(20.0, EGait::Idle, 1.0) == EGait::Walk);
	DABDABA_CHECK(PickGait(260.0, EGait::Walk, 1.0) == EGait::Walk); // just past the jog line, not past the band
	DABDABA_CHECK(PickGait(280.0, EGait::Walk, 1.0) == EGait::Jog);
	DABDABA_CHECK(PickGait(240.0, EGait::Jog, 1.0) == EGait::Jog); // just under, still jogging
	DABDABA_CHECK(PickGait(220.0, EGait::Jog, 1.0) == EGait::Walk);
	DABDABA_CHECK(PickGait(700.0, EGait::Idle, 1.0) == EGait::Sprint); // several steps at once
	DABDABA_CHECK(PickGait(700.0, EGait::Run, 0.1) == EGait::Run); // too tired to sprint
	DABDABA_CHECK(PickGait(0.0, EGait::Sprint, 1.0) == EGait::Idle);
	DABDABA_CHECK_EQ(std::string(GaitName(EGait::Jog)), std::string("jog"));
	for (int G = 1; G <= 4; ++G) DABDABA_CHECK(ClipSpeed(static_cast<EGait>(G)) > ClipSpeed(static_cast<EGait>(G - 1)));
}

DABDABA_TEST(AnimRules, LocomotionEvents)
{
	FLocomotionInput In;
	In.SpeedCmS = 50.0;
	In.bHasInput = true;
	DABDABA_CHECK(DetectLocomotionEvent(In) == ELocomotionEvent::Start);

	In.PreviousSpeedCmS = 300.0;
	In.SpeedCmS = 280.0;
	In.bHasInput = false;
	DABDABA_CHECK(DetectLocomotionEvent(In) == ELocomotionEvent::Stop);

	In.bHasInput = true;
	In.InputAgainstVelocityDeg = 170.0;
	DABDABA_CHECK(DetectLocomotionEvent(In) == ELocomotionEvent::Pivot);
	In.InputAgainstVelocityDeg = -200.0; // wraps to 160
	DABDABA_CHECK(DetectLocomotionEvent(In) == ELocomotionEvent::Pivot);
	In.InputAgainstVelocityDeg = 40.0;
	DABDABA_CHECK(DetectLocomotionEvent(In) == ELocomotionEvent::None);
	In.SpeedCmS = 100.0;
	In.InputAgainstVelocityDeg = 170.0;
	DABDABA_CHECK(DetectLocomotionEvent(In) == ELocomotionEvent::None); // too slow to pivot

	FLocomotionInput Still;
	Still.AimOffsetDeg = 95.0;
	DABDABA_CHECK(DetectLocomotionEvent(Still) == ELocomotionEvent::TurnInPlace);
	Still.AimOffsetDeg = 30.0;
	DABDABA_CHECK(DetectLocomotionEvent(Still) == ELocomotionEvent::None);

	FLocomotionInput Fall;
	Fall.bWasFalling = true;
	Fall.bFalling = true;
	DABDABA_CHECK(DetectLocomotionEvent(Fall) == ELocomotionEvent::None);
	Fall.bFalling = false;
	DABDABA_CHECK(DetectLocomotionEvent(Fall) == ELocomotionEvent::Land);
	DABDABA_CHECK(IsHeavyLand(-900.0));
	DABDABA_CHECK(!IsHeavyLand(-300.0));
}

DABDABA_TEST(AnimRules, StrideWarpSplitsTheGap)
{
	FStrideWarp Same = StrideWarp(160.0, 160.0);
	DABDABA_CHECK_NEAR(Same.PlayRate, 1.0, 1e-9);
	DABDABA_CHECK_NEAR(Same.StrideScale, 1.0, 1e-9);
	FStrideWarp Fast = StrideWarp(240.0, 160.0); // 1.5x
	DABDABA_CHECK_NEAR(Fast.PlayRate, 1.2, 1e-9);
	DABDABA_CHECK_NEAR(Fast.PlayRate * Fast.StrideScale, 1.5, 1e-9); // the feet still cover the real distance
	FStrideWarp Slow = StrideWarp(80.0, 160.0);
	DABDABA_CHECK_NEAR(Slow.PlayRate, 0.8, 1e-9);
	DABDABA_CHECK_NEAR(Slow.PlayRate * Slow.StrideScale, 0.5, 1e-9);
	DABDABA_CHECK_NEAR(StrideWarp(0.0, 160.0).PlayRate, 1.0, 1e-9);
}

DABDABA_TEST(AnimRules, LeanGrowsWithSpeedAndIsLimited)
{
	DABDABA_CHECK_NEAR(LeanFromAcceleration(500.0, 0.0, 0.0).RollDeg, 0.0, 1e-9);
	const FLean Hard = LeanFromAcceleration(2000.0, 0.0, 600.0);
	DABDABA_CHECK_NEAR(Hard.RollDeg, 12.0, 1e-9);
	DABDABA_CHECK(LeanFromAcceleration(-200.0, 0.0, 600.0).RollDeg < 0.0);
	DABDABA_CHECK(LeanFromAcceleration(0.0, 400.0, 600.0).PitchDeg > 0.0);
	DABDABA_CHECK(LeanFromAcceleration(0.0, 5000.0, 600.0).PitchDeg <= 8.0);
}

DABDABA_TEST(AnimRules, TwoBoneIkKeepsLengthsAndReaches)
{
	const FV3 Hip{0, 0, 100}, Knee{0, 0, 55}, Ankle{0, 0, 10};
	const FV3 Pole{100, 0, 55}; // knee bends forward
	const FV3 Target{10, 0, 25};
	const FTwoBoneResult R = SolveTwoBoneIK(Hip, Knee, Ankle, Target, Pole);
	DABDABA_CHECK(R.bReached);
	DABDABA_CHECK_NEAR(Length(Sub(R.Mid, Hip)), 45.0, 1e-6);
	DABDABA_CHECK_NEAR(Length(Sub(R.End, R.Mid)), 45.0, 1e-6);
	DABDABA_CHECK_NEAR(Length(Sub(R.End, Target)), 0.0, 1e-3);
	DABDABA_CHECK(R.Mid.X > 0.0); // towards the pole

	const FTwoBoneResult Far = SolveTwoBoneIK(Hip, Knee, Ankle, FV3{0, 0, -200}, Pole);
	DABDABA_CHECK(!Far.bReached);
	DABDABA_CHECK_NEAR(Length(Sub(Far.End, Hip)), 90.0, 1e-3);

	// A pole straight along the limb still bends somewhere sensible.
	const FTwoBoneResult Odd = SolveTwoBoneIK(Hip, Knee, Ankle, FV3{0, 0, 30}, FV3{0, 0, -500});
	DABDABA_CHECK_NEAR(Length(Sub(Odd.Mid, Hip)), 45.0, 1e-6);
	DABDABA_CHECK_NEAR(Odd.End.Z, 30.0, 1e-3);
}

DABDABA_TEST(AnimRules, FeetOnStepsAndSlopes)
{
	FFootTrace Kerb{true, 15.0, {0, 0, 1}};
	FFootTrace Road{true, 0.0, {0, 0, 1}};
	FFootPlacement P = PlaceFeet(Kerb, Road, 0.0, 0.0, true);
	DABDABA_CHECK_NEAR(P.PelvisOffsetZ, 0.0, 1e-9);
	DABDABA_CHECK_NEAR(P.LeftOffsetZ, 15.0, 1e-9);
	DABDABA_CHECK_NEAR(P.Alpha, 1.0, 1e-9);

	// Standing on a kerb with one foot hanging down: the pelvis drops for the lower foot.
	FFootTrace Gutter{true, -12.0, {0, 0, 1}};
	P = PlaceFeet(Road, Gutter, 0.0, 0.0, true);
	DABDABA_CHECK_NEAR(P.PelvisOffsetZ, -12.0, 1e-9);

	// A wall or a car roof is not a step.
	FFootTrace Roof{true, 140.0, {0, 0, 1}};
	P = PlaceFeet(Roof, Road, 0.0, 0.0, true);
	DABDABA_CHECK_NEAR(P.LeftOffsetZ, 0.0, 1e-9);

	// Slopes: 20 degrees up ahead lifts the toes.
	const double S = std::sin(20.0 * 3.14159265358979 / 180.0), C = std::cos(20.0 * 3.14159265358979 / 180.0);
	FFootTrace Up{true, 0.0, {-S, 0, C}};
	P = PlaceFeet(Up, Up, 0.0, 0.0, true);
	DABDABA_CHECK_NEAR(P.LeftPitchDeg, 20.0, 1e-6);
	DABDABA_CHECK_NEAR(P.RightRollDeg, 0.0, 1e-6);
	FFootTrace Steep{true, 0.0, {-0.8, 0, 0.2}};
	DABDABA_CHECK_NEAR(PlaceFeet(Steep, Steep, 0.0, 0.0, true).LeftPitchDeg, 30.0, 1e-9);

	DABDABA_CHECK_NEAR(PlaceFeet(Kerb, Road, 0.0, 600.0, true).Alpha, 0.0, 1e-9); // sprinting
	DABDABA_CHECK_NEAR(PlaceFeet(Kerb, Road, 0.0, 360.0, true).Alpha, 0.5, 1e-9);
	DABDABA_CHECK_NEAR(PlaceFeet(Kerb, Road, 0.0, 0.0, false).Alpha, 0.0, 1e-9); // in the air
}

DABDABA_TEST(AnimRules, LookAtSpreadsAndFades)
{
	FLookAt L = SpreadLookAt(0.0, 0.0);
	DABDABA_CHECK_NEAR(L.Weight, 1.0, 1e-9);
	L = SpreadLookAt(57.0, 10.0);
	DABDABA_CHECK_NEAR(L.SpineYawDeg + L.NeckYawDeg + L.HeadYawDeg, 57.0, 1e-9);
	DABDABA_CHECK(L.HeadYawDeg > L.NeckYawDeg && L.NeckYawDeg > L.SpineYawDeg);
	DABDABA_CHECK_NEAR(L.HeadPitchDeg, 10.0, 1e-9);
	L = SpreadLookAt(100.0, 80.0); // past what the body turns: each part at its limit
	DABDABA_CHECK_NEAR(L.HeadYawDeg, 45.0, 1e-9);
	DABDABA_CHECK_NEAR(L.SpineYawDeg, 20.0, 1e-9);
	DABDABA_CHECK_NEAR(L.HeadPitchDeg, 35.0, 1e-9);
	L = SpreadLookAt(-130.0, 0.0);
	DABDABA_CHECK_NEAR(L.Weight, 0.5, 1e-9);
	DABDABA_CHECK(L.HeadYawDeg < 0.0);
	L = SpreadLookAt(180.0, 0.0);
	DABDABA_CHECK_NEAR(L.Weight, 0.0, 1e-9);
	DABDABA_CHECK_NEAR(L.HeadYawDeg, 0.0, 1e-9);
	DABDABA_CHECK_NEAR(SpreadLookAt(380.0, 0.0).Weight, 1.0, 1e-9); // 20 degrees
}

DABDABA_TEST(AnimRules, BodyPoseFromNeedsAndWeather)
{
	FBodyInput Rest;
	FBodyPose P = BodyPoseFrom(Rest);
	DABDABA_CHECK_NEAR(P.BreathsPerMinute, 14.0, 1e-9);
	DABDABA_CHECK_NEAR(P.Shiver, 0.0, 1e-9);

	FBodyInput Spent;
	Spent.StaminaShare = 0.0;
	Spent.bExerting = true;
	P = BodyPoseFrom(Spent);
	DABDABA_CHECK_NEAR(P.BreathsPerMinute, 44.0, 1e-9);
	DABDABA_CHECK_NEAR(P.BreathDepth, 1.0, 1e-9);
	DABDABA_CHECK(P.Slump >= 0.2);

	FBodyInput MonsoonWarm;
	MonsoonWarm.Wetness = 1.0;
	MonsoonWarm.AirTemperatureC = 27.0;
	DABDABA_CHECK_NEAR(BodyPoseFrom(MonsoonWarm).Shiver, 0.0, 1e-9); // Mumbai rain is warm

	FBodyInput HillCold = MonsoonWarm;
	HillCold.AirTemperatureC = 14.0;
	DABDABA_CHECK_NEAR(BodyPoseFrom(HillCold).Shiver, 1.0, 1e-9);

	FBodyInput Heat;
	Heat.AirTemperatureC = 38.0;
	DABDABA_CHECK_NEAR(BodyPoseFrom(Heat).HeatFidget, 0.75, 1e-9);
	Heat.Wetness = 1.0;
	DABDABA_CHECK_NEAR(BodyPoseFrom(Heat).HeatFidget, 0.0, 1e-9);

	FBodyInput Hurt;
	Hurt.bInjured = true;
	DABDABA_CHECK_NEAR(BodyPoseFrom(Hurt).Limp, 1.0, 1e-9);

	// Breathing stays within its depth and repeats each breath.
	const FBodyPose B = BodyPoseFrom(Rest);
	for (double T = 0.0; T < 10.0; T += 0.1)
	{
		DABDABA_CHECK(BreathAt(B, T) >= -1e-9);
		DABDABA_CHECK(BreathAt(B, T) <= B.BreathDepth + 1e-9);
	}
	DABDABA_CHECK_NEAR(BreathAt(B, 1.0), BreathAt(B, 1.0 + 60.0 / 14.0), 1e-9);
}

DABDABA_TEST(AnimRules, HitReactionFlinchesAndSettles)
{
	FHitReaction H;
	H = AddHit(H, FV3{1, 0, 0}, 1.0);
	DABDABA_CHECK_NEAR(H.Pitch.Value, -18.0, 1e-9); // rocks back
	H = AddHit(H, FV3{1, 0, 0}, 1.0);
	DABDABA_CHECK_NEAR(H.Pitch.Value, -18.0, 1e-9); // limited
	FHitReaction Side = AddHit({}, FV3{0, 1, 0}, 0.5);
	DABDABA_CHECK(Side.Roll.Value < 0.0);
	for (int I = 0; I < 120; ++I) H = StepHitReaction(H, 1.0 / 30.0);
	DABDABA_CHECK(std::fabs(H.Pitch.Value) < 0.5);
}

DABDABA_TEST(AnimRules, VehiclesLeanAndSteer)
{
	DABDABA_CHECK_NEAR(TwoWheelerLeanDeg(0.0, 30.0), 0.0, 1e-9);
	// 36 km/h (10 m/s) turning at 45 degrees a second: atan(10 * 0.785 / 9.81) ~ 38.7 degrees.
	DABDABA_CHECK_NEAR(TwoWheelerLeanDeg(1000.0, 45.0), 38.67, 0.05);
	DABDABA_CHECK_NEAR(TwoWheelerLeanDeg(2000.0, 90.0), 40.0, 1e-9);
	DABDABA_CHECK(TwoWheelerLeanDeg(1000.0, -10.0) < 0.0);
	DABDABA_CHECK_NEAR(RiderBodyLeanDeg(20.0), 23.0, 1e-9);

	FV3 L, R;
	SteeringWheelHands(0.0, 19.0, L, R);
	DABDABA_CHECK(L.Y < 0.0 && R.Y > 0.0);
	DABDABA_CHECK_NEAR(L.Z, R.Z, 1e-9);
	DABDABA_CHECK_NEAR(Length(L), 19.0, 1e-9);
	SteeringWheelHands(45.0, 19.0, L, R); // turning right: the left hand rises over the top
	DABDABA_CHECK(L.Z > R.Z);
	FV3 L2, R2;
	SteeringWheelHands(400.0, 19.0, L2, R2);
	SteeringWheelHands(90.0, 19.0, L, R);
	DABDABA_CHECK_NEAR(L2.Y, L.Y, 1e-9);

	DABDABA_CHECK(CabinSway(500.0, 0.0).RollDeg < 0.0);
	DABDABA_CHECK_NEAR(CabinSway(99999.0, 0.0).RollDeg, -6.0, 1e-9);
	DABDABA_CHECK(CabinSway(0.0, 300.0).PitchDeg < 0.0);
}

DABDABA_TEST(AnimRules, LevelOfDetailPerTier)
{
	FAnimLodInput Me;
	Me.bLocallyControlled = true;
	FAnimLod L = AnimLodFor(Me);
	DABDABA_CHECK(L.bMotionMatching && L.bFootIK && L.UpdateEvery == 1);
	DABDABA_CHECK(!L.bClothSim && !L.bFacial); // Standard
	Me.Tier = EAnimTier::Ultra;
	DABDABA_CHECK(AnimLodFor(Me).bClothSim);

	FAnimLodInput Near;
	Near.DistanceM = 5.0;
	L = AnimLodFor(Near);
	DABDABA_CHECK(!L.bMotionMatching && !L.bFootIK && L.bLookAt && L.UpdateEvery == 1);
	Near.Tier = EAnimTier::High;
	DABDABA_CHECK(AnimLodFor(Near).bMotionMatching);

	FAnimLodInput Mid;
	Mid.DistanceM = 25.0;
	DABDABA_CHECK_EQ(AnimLodFor(Mid).UpdateEvery, 3);
	Mid.Tier = EAnimTier::Ultra;
	DABDABA_CHECK_EQ(AnimLodFor(Mid).UpdateEvery, 2);
	DABDABA_CHECK(AnimLodFor(Mid).bMotionMatching);

	FAnimLodInput Far;
	Far.DistanceM = 60.0;
	Far.Tier = EAnimTier::Ultra;
	L = AnimLodFor(Far);
	DABDABA_CHECK(L.UpdateEvery == 4 && !L.bProceduralBody && !L.bLookAt);
	Far.DistanceM = 200.0;
	DABDABA_CHECK_EQ(AnimLodFor(Far).UpdateEvery, 8);

	FAnimLodInput Hidden;
	Hidden.bOnScreen = false;
	Hidden.DistanceM = 2.0;
	DABDABA_CHECK_EQ(AnimLodFor(Hidden).UpdateEvery, 8);

	FAnimLodInput Story = Far;
	Story.bInStoryScene = true;
	L = AnimLodFor(Story);
	DABDABA_CHECK(L.UpdateEvery == 1 && L.bFacial);

	// Every step further away costs the same or less.
	for (int T = 0; T < 3; ++T)
	{
		int Last = 0;
		for (double D : {1.0, 20.0, 50.0, 100.0})
		{
			FAnimLodInput I;
			I.Tier = static_cast<EAnimTier>(T);
			I.DistanceM = D;
			const int Every = AnimLodFor(I).UpdateEvery;
			DABDABA_CHECK(Every >= Last);
			Last = Every;
		}
	}
}

DABDABA_TEST(AnimRules, ActionsStartOnlyWhenAllowed)
{
	const std::vector<FAnimDef> Defs{
		{"act_sit_bench", "social", "FullBody", true, 4.0, true, false, "none"},
		{"job_chai_pour", "jobs", "UpperBody", false, 3.0, false, false, "none"},
		{"veh_auto_wave", "vehicle", "UpperBody", false, 2.0, true, true, "none"},
		{"inj_downed_idle", "injury", "FullBody", true, 2.0, false, false, "none"},
	};
	FActionContext Player;
	DABDABA_CHECK(CanStartAction("act_sit_bench", Defs, Player) == EActionAnimError::Ok);
	DABDABA_CHECK(CanStartAction("nope", Defs, Player) == EActionAnimError::Unknown);
	DABDABA_CHECK(CanStartAction("job_chai_pour", Defs, Player) == EActionAnimError::NotRequestable);
	FActionContext Server;
	Server.bFromServerEvent = true;
	DABDABA_CHECK(CanStartAction("job_chai_pour", Defs, Server) == EActionAnimError::Ok);

	FActionContext Driving = Player;
	Driving.bInVehicle = true;
	DABDABA_CHECK(CanStartAction("act_sit_bench", Defs, Driving) == EActionAnimError::InVehicle);
	DABDABA_CHECK(CanStartAction("veh_auto_wave", Defs, Driving) == EActionAnimError::Ok);

	FActionContext Busy = Player;
	Busy.bBusy = true;
	DABDABA_CHECK(CanStartAction("act_sit_bench", Defs, Busy) == EActionAnimError::Busy);
	DABDABA_CHECK(CanStartAction("veh_auto_wave", Defs, Busy) == EActionAnimError::Ok); // upper body layers on top

	FActionContext Down = Server;
	Down.bDowned = true;
	DABDABA_CHECK(CanStartAction("job_chai_pour", Defs, Down) == EActionAnimError::Downed);
	DABDABA_CHECK(CanStartAction("inj_downed_idle", Defs, Down) == EActionAnimError::Ok);
	DABDABA_CHECK(FindAnim("veh_auto_wave", Defs) != nullptr);
}
