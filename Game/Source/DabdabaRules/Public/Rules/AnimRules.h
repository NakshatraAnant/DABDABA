// Copyright DABDABA. All rights reserved.
//
// Character animation rules (docs/04_Art_and_UI.md, "Animation"; data/tables/animations.json).
// Engine-free maths behind UDabdabaAnimInstance and FAnimNode_DabdabaProceduralLayer: gait choice with
// hysteresis, locomotion events, stride warping, lean, critically damped springs, two-bone IK, foot placement,
// look-at spread over spine, neck and head, breathing and shivering from the body's state, hit reactions,
// two-wheeler rider lean and the animation level of detail for each graphics tier.
// Animation is cosmetic: nothing here decides damage, money, arrests or evidence.

#pragma once

#include <array>
#include <string>
#include <vector>

namespace dabdaba::rules::anim
{
	/** Centimetres, Unreal axes: X forward, Y right, Z up. */
	struct FV3
	{
		double X = 0.0;
		double Y = 0.0;
		double Z = 0.0;
	};

	FV3 Add(const FV3& A, const FV3& B);
	FV3 Sub(const FV3& A, const FV3& B);
	FV3 Scale(const FV3& A, double S);
	double Dot(const FV3& A, const FV3& B);
	FV3 Cross(const FV3& A, const FV3& B);
	double Length(const FV3& A);
	/** Unit vector, or zero for a zero vector. */
	FV3 Normal(const FV3& A);

	// ---------------------------------------------------------------- springs

	/** A value that follows a target with a critically damped spring (no overshoot). */
	struct FSpring
	{
		double Value = 0.0;
		double Velocity = 0.0;
	};

	/** Exact step of a critically damped spring. HalfLife is the time to close half the gap; 0 snaps. */
	FSpring StepSpring(const FSpring& Now, double Target, double HalfLifeSeconds, double DeltaSeconds);

	/** An under-damped spring for things that should bounce a little (a load on the head, a bag). */
	FSpring StepBouncySpring(const FSpring& Now, double Target, double FrequencyHz, double DampingRatio, double DeltaSeconds);

	// ---------------------------------------------------------------- gait

	enum class EGait : int
	{
		Idle,
		Walk,
		Jog,
		Run,
		Sprint
	};

	const char* GaitName(EGait Gait);

	/** Speeds in cm/s where each gait starts. Below WalkFrom the character is idle. */
	struct FGaitSpeeds
	{
		double WalkFrom = 10.0;
		double JogFrom = 250.0;
		double RunFrom = 420.0;
		double SprintFrom = 560.0;
		/** A gait only changes once the speed is this far past the line, so it does not flicker. */
		double Hysteresis = 25.0;
		/** Below this stamina share the character cannot sprint and runs instead. */
		double SprintStaminaMin = 0.15;
	};

	EGait PickGait(double SpeedCmS, EGait Current, double StaminaShare, const FGaitSpeeds& Speeds = {});

	/** Speed of the source clip for each gait, cm/s, for stride warping. */
	double ClipSpeed(EGait Gait);

	enum class ELocomotionEvent : int
	{
		None,
		Start,
		Stop,
		Pivot,
		TurnInPlace,
		Land
	};

	struct FLocomotionInput
	{
		double SpeedCmS = 0.0;
		double PreviousSpeedCmS = 0.0;
		/** Wanted direction of travel against the current velocity, degrees, -180..180. */
		double InputAgainstVelocityDeg = 0.0;
		bool bHasInput = false;
		/** Facing against the controller's aim, degrees, -180..180, when standing still. */
		double AimOffsetDeg = 0.0;
		bool bWasFalling = false;
		bool bFalling = false;
		double FallSpeedCmS = 0.0;
	};

	/** The thresholds behind DetectLocomotionEvent. */
	struct FLocomotionLimits
	{
		double MovingFrom = 10.0;
		double PivotFromDeg = 130.0;
		double PivotMinSpeed = 150.0;
		double TurnInPlaceFromDeg = 70.0;
		/** Landing faster than this plays the heavy land; slower lands blend in. */
		double HeavyLandSpeed = 700.0;
	};

	ELocomotionEvent DetectLocomotionEvent(const FLocomotionInput& In, const FLocomotionLimits& Limits = {});

	/** True when a landing should play the heavy land clip. */
	bool IsHeavyLand(double FallSpeedCmS, const FLocomotionLimits& Limits = {});

	/** Play rate and stride length that make a clip match the real speed without sliding feet. */
	struct FStrideWarp
	{
		double PlayRate = 1.0;
		double StrideScale = 1.0;
	};

	/** Play rate covers the first part of the gap (kept within MinRate..MaxRate), stride length the rest. */
	FStrideWarp StrideWarp(double SpeedCmS, double ClipSpeedCmS, double MinRate = 0.8, double MaxRate = 1.2);

	/** Body lean, degrees, from sideways and forward acceleration (cm/s^2). Positive roll leans right. */
	struct FLean
	{
		double RollDeg = 0.0;
		double PitchDeg = 0.0;
	};

	FLean LeanFromAcceleration(double SidewaysAccel, double ForwardAccel, double SpeedCmS, double MaxRollDeg = 12.0, double MaxPitchDeg = 8.0);

	// ---------------------------------------------------------------- IK

	struct FTwoBoneResult
	{
		FV3 Mid;
		FV3 End;
		/** False when the target is out of reach and the limb is fully stretched towards it. */
		bool bReached = true;
	};

	/**
	 * Two-bone IK (thigh-calf-foot, upper arm-forearm-hand). Keeps bone lengths, bends the middle joint
	 * towards Pole and puts the end on Target, or as close as the limb reaches.
	 */
	FTwoBoneResult SolveTwoBoneIK(const FV3& Root, const FV3& Mid, const FV3& End, const FV3& Target, const FV3& Pole);

	/** One trace from above a foot to the ground. */
	struct FFootTrace
	{
		bool bHit = false;
		/** Height of the ground under the foot, cm, world. */
		double GroundZ = 0.0;
		FV3 GroundNormal{0.0, 0.0, 1.0};
	};

	struct FFootPlacement
	{
		/** Lower the pelvis by this much (cm, never positive) so the lower foot can reach. */
		double PelvisOffsetZ = 0.0;
		/** Lift of each foot from its animated height, cm. */
		double LeftOffsetZ = 0.0;
		double RightOffsetZ = 0.0;
		/** Foot pitch and roll to lie flat on the ground, degrees. */
		double LeftPitchDeg = 0.0;
		double LeftRollDeg = 0.0;
		double RightPitchDeg = 0.0;
		double RightRollDeg = 0.0;
		/** 0 turns foot placement off (falling, in a vehicle, swimming). */
		double Alpha = 1.0;
	};

	/**
	 * Feet on stairs, kerbs and slopes. CapsuleBaseZ is where the animation thinks the ground is. Steps
	 * taller than MaxStepCm are ignored (the trace hit something else). Placement fades out when moving fast.
	 */
	FFootPlacement PlaceFeet(const FFootTrace& Left, const FFootTrace& Right, double CapsuleBaseZ, double SpeedCmS,
		bool bOnGround, double MaxStepCm = 45.0, double FadeFromSpeed = 450.0);

	/** Foot pitch and roll, degrees, that lay a foot flat on a ground normal. */
	void FootAnglesFromNormal(const FV3& Normal, double& OutPitchDeg, double& OutRollDeg);

	// ---------------------------------------------------------------- look-at

	struct FLookAtLimits
	{
		double SpineYawDeg = 20.0;
		double NeckYawDeg = 30.0;
		double HeadYawDeg = 45.0;
		double HeadPitchUpDeg = 35.0;
		double HeadPitchDownDeg = 40.0;
		/** Beyond this yaw the target is behind the character and the look fades out. */
		double FadeFromDeg = 110.0;
		double FadeToDeg = 150.0;
	};

	struct FLookAt
	{
		double SpineYawDeg = 0.0;
		double NeckYawDeg = 0.0;
		double HeadYawDeg = 0.0;
		double HeadPitchDeg = 0.0;
		double Weight = 0.0;
	};

	/** Spreads a look direction (relative to the chest, degrees) over spine, neck and head, eyes first. */
	FLookAt SpreadLookAt(double YawDeg, double PitchDeg, const FLookAtLimits& Limits = {});

	// ---------------------------------------------------------------- body state

	struct FBodyInput
	{
		/** 0..1 */
		double StaminaShare = 1.0;
		/** 0..1, from needs (sleep). */
		double Tiredness = 0.0;
		/** 0..1, from FBodyWetness. */
		double Wetness = 0.0;
		double AirTemperatureC = 28.0;
		bool bInjured = false;
		bool bExerting = false;
	};

	struct FBodyPose
	{
		/** Breaths a minute. */
		double BreathsPerMinute = 14.0;
		/** 0..1, how far the chest moves. */
		double BreathDepth = 0.25;
		/** 0..1 */
		double Shiver = 0.0;
		/** 0..1, shoulders drop and head hangs. */
		double Slump = 0.0;
		/** 0..1, the injured limp layer. */
		double Limp = 0.0;
		/** 0..1, wiping sweat and fanning in the heat. */
		double HeatFidget = 0.0;
	};

	FBodyPose BodyPoseFrom(const FBodyInput& In);

	/** Chest lift, 0..1, at a moment, for a breathing pose at time Seconds. */
	double BreathAt(const FBodyPose& Pose, double Seconds);

	// ---------------------------------------------------------------- hit reactions

	/** A procedural flinch on the spine that decays with a spring; it never changes the damage. */
	struct FHitReaction
	{
		FSpring Pitch;
		FSpring Roll;
		FSpring Yaw;
	};

	/** Adds a hit from a direction in the character's frame (X forward, Y right), strength 0..1. */
	FHitReaction AddHit(const FHitReaction& Now, const FV3& FromDirection, double Strength, double MaxDeg = 18.0);

	/** Lets the flinch settle back. */
	FHitReaction StepHitReaction(const FHitReaction& Now, double DeltaSeconds, double FrequencyHz = 3.5, double Damping = 0.45);

	// ---------------------------------------------------------------- vehicles

	/**
	 * Lean of a two-wheeler and its rider into a turn, degrees: atan(v * yaw rate / g), limited. Positive
	 * yaw rate (turning right) leans right.
	 */
	double TwoWheelerLeanDeg(double SpeedCmS, double YawRateDegS, double MaxLeanDeg = 40.0);

	/** How far the rider's body leans on top of the machine (a little more than the bike, for the look). */
	double RiderBodyLeanDeg(double BikeLeanDeg, double Extra = 0.15);

	/** Hands on a steering wheel of RadiusCm turned SteerDeg: hand positions in the wheel's plane (Y right, Z up). */
	void SteeringWheelHands(double SteerDeg, double RadiusCm, FV3& OutLeft, FV3& OutRight);

	/** Car body roll (degrees) and pitch from acceleration, for drivers' and passengers' heads to sway with. */
	FLean CabinSway(double SidewaysAccel, double ForwardAccel);

	// ---------------------------------------------------------------- level of detail

	enum class EAnimTier : int
	{
		Standard,
		High,
		Ultra
	};

	struct FAnimLodInput
	{
		EAnimTier Tier = EAnimTier::Standard;
		double DistanceM = 0.0;
		bool bOnScreen = true;
		bool bLocallyControlled = false;
		/** In a cutscene or story conversation: full quality whatever the distance. */
		bool bInStoryScene = false;
	};

	struct FAnimLod
	{
		/** 1 updates every frame, 2 every other frame and so on. */
		int UpdateEvery = 1;
		bool bMotionMatching = false;
		bool bFootIK = false;
		bool bLookAt = false;
		bool bProceduralBody = false;
		bool bHitReactions = false;
		bool bClothSim = false;
		bool bFacial = false;
	};

	FAnimLod AnimLodFor(const FAnimLodInput& In);

	// ---------------------------------------------------------------- catalogue

	/** One row of data/tables/animations.json, as the rules need it. */
	struct FAnimDef
	{
		std::string Id;
		std::string Set;
		std::string Slot;
		bool bLoop = false;
		double DurationSeconds = 1.0;
		/** Players can ask for it themselves (social actions); the rest only start from server events. */
		bool bPlayerCanRequest = false;
		bool bAllowedInVehicle = false;
		/** "none" or "army"; history clips of violence are only ever against armies (CLAUDE.md). */
		std::string Violence = "none";
	};

	const FAnimDef* FindAnim(const std::string& Id, const std::vector<FAnimDef>& Defs);

	enum class EActionAnimError : int
	{
		Ok,
		Unknown,
		NotRequestable,
		InVehicle,
		Busy,
		Downed
	};

	struct FActionContext
	{
		bool bFromServerEvent = false;
		bool bInVehicle = false;
		bool bDowned = false;
		/** Another full-body action is still playing and cannot be cut. */
		bool bBusy = false;
	};

	/** Whether an action clip may start. A player request only starts requestable clips. */
	EActionAnimError CanStartAction(const std::string& Id, const std::vector<FAnimDef>& Defs, const FActionContext& Context);
}
