// Copyright DABDABA. All rights reserved.

#include "Rules/AnimRules.h"

#include <algorithm>
#include <cmath>

namespace dabdaba::rules::anim
{
	namespace
	{
		constexpr double Pi = 3.14159265358979323846;
		constexpr double Gravity = 980.665; // cm/s^2
		double Rad(double Deg) { return Deg * Pi / 180.0; }
		double Deg(double Rad) { return Rad * 180.0 / Pi; }
		double Clamp(double V, double Lo, double Hi) { return std::min(std::max(V, Lo), Hi); }
		double Wrap180(double Deg)
		{
			double D = std::fmod(Deg + 180.0, 360.0);
			if (D < 0.0) D += 360.0;
			return D - 180.0;
		}
	}

	FV3 Add(const FV3& A, const FV3& B) { return {A.X + B.X, A.Y + B.Y, A.Z + B.Z}; }
	FV3 Sub(const FV3& A, const FV3& B) { return {A.X - B.X, A.Y - B.Y, A.Z - B.Z}; }
	FV3 Scale(const FV3& A, double S) { return {A.X * S, A.Y * S, A.Z * S}; }
	double Dot(const FV3& A, const FV3& B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }
	FV3 Cross(const FV3& A, const FV3& B) { return {A.Y * B.Z - A.Z * B.Y, A.Z * B.X - A.X * B.Z, A.X * B.Y - A.Y * B.X}; }
	double Length(const FV3& A) { return std::sqrt(Dot(A, A)); }
	FV3 Normal(const FV3& A)
	{
		const double L = Length(A);
		return L > 1e-9 ? Scale(A, 1.0 / L) : FV3{};
	}

	// ---------------------------------------------------------------- springs

	FSpring StepSpring(const FSpring& Now, double Target, double HalfLifeSeconds, double DeltaSeconds)
	{
		if (HalfLifeSeconds <= 1e-6) return {Target, 0.0};
		if (DeltaSeconds <= 0.0) return Now;
		// Exact solution of a critically damped spring (no overshoot at any frame rate).
		const double Y = (4.0 * std::log(2.0) / HalfLifeSeconds) / 2.0;
		const double J0 = Now.Value - Target;
		const double J1 = Now.Velocity + J0 * Y;
		const double E = std::exp(-Y * DeltaSeconds);
		return {E * (J0 + J1 * DeltaSeconds) + Target, E * (Now.Velocity - J1 * Y * DeltaSeconds)};
	}

	FSpring StepBouncySpring(const FSpring& Now, double Target, double FrequencyHz, double DampingRatio, double DeltaSeconds)
	{
		if (DeltaSeconds <= 0.0) return Now;
		const double Omega = 2.0 * Pi * std::max(FrequencyHz, 0.01);
		const double Zeta = Clamp(DampingRatio, 0.0, 4.0);
		// Fixed sub-steps keep it stable at 30 fps and on a hitch.
		const int Steps = std::max(1, static_cast<int>(std::ceil(DeltaSeconds * 240.0)));
		const double H = DeltaSeconds / Steps;
		FSpring S = Now;
		for (int I = 0; I < Steps; ++I)
		{
			const double Accel = -Omega * Omega * (S.Value - Target) - 2.0 * Zeta * Omega * S.Velocity;
			S.Velocity += Accel * H;
			S.Value += S.Velocity * H;
		}
		return S;
	}

	// ---------------------------------------------------------------- gait

	const char* GaitName(EGait Gait)
	{
		switch (Gait)
		{
		case EGait::Idle: return "idle";
		case EGait::Walk: return "walk";
		case EGait::Jog: return "jog";
		case EGait::Run: return "run";
		case EGait::Sprint: return "sprint";
		}
		return "idle";
	}

	namespace
	{
		double GaitFrom(EGait Gait, const FGaitSpeeds& S)
		{
			switch (Gait)
			{
			case EGait::Idle: return 0.0;
			case EGait::Walk: return S.WalkFrom;
			case EGait::Jog: return S.JogFrom;
			case EGait::Run: return S.RunFrom;
			case EGait::Sprint: return S.SprintFrom;
			}
			return 0.0;
		}
		// Small lines get a small band, so a character still starts walking at a crawl.
		double Band(EGait Gait, const FGaitSpeeds& S) { return std::min(S.Hysteresis, GaitFrom(Gait, S) * 0.5); }
	}

	EGait PickGait(double SpeedCmS, EGait Current, double StaminaShare, const FGaitSpeeds& Speeds)
	{
		int G = static_cast<int>(Current);
		while (G < static_cast<int>(EGait::Sprint))
		{
			const EGait Next = static_cast<EGait>(G + 1);
			if (SpeedCmS >= GaitFrom(Next, Speeds) + Band(Next, Speeds)) ++G;
			else break;
		}
		while (G > static_cast<int>(EGait::Idle))
		{
			const EGait Here = static_cast<EGait>(G);
			if (SpeedCmS < GaitFrom(Here, Speeds) - Band(Here, Speeds)) --G;
			else break;
		}
		if (G == static_cast<int>(EGait::Sprint) && StaminaShare < Speeds.SprintStaminaMin) G = static_cast<int>(EGait::Run);
		return static_cast<EGait>(G);
	}

	double ClipSpeed(EGait Gait)
	{
		switch (Gait)
		{
		case EGait::Idle: return 0.0;
		case EGait::Walk: return 160.0;
		case EGait::Jog: return 340.0;
		case EGait::Run: return 480.0;
		case EGait::Sprint: return 640.0;
		}
		return 0.0;
	}

	ELocomotionEvent DetectLocomotionEvent(const FLocomotionInput& In, const FLocomotionLimits& L)
	{
		if (In.bWasFalling && !In.bFalling) return ELocomotionEvent::Land;
		if (In.bFalling) return ELocomotionEvent::None;
		const bool bMoving = In.SpeedCmS >= L.MovingFrom;
		const bool bWasMoving = In.PreviousSpeedCmS >= L.MovingFrom;
		if (!bWasMoving && bMoving) return ELocomotionEvent::Start;
		if (bWasMoving && !In.bHasInput) return ELocomotionEvent::Stop;
		if (bMoving && In.bHasInput && std::fabs(Wrap180(In.InputAgainstVelocityDeg)) >= L.PivotFromDeg && In.SpeedCmS >= L.PivotMinSpeed)
			return ELocomotionEvent::Pivot;
		if (!bMoving && !In.bHasInput && std::fabs(Wrap180(In.AimOffsetDeg)) >= L.TurnInPlaceFromDeg) return ELocomotionEvent::TurnInPlace;
		return ELocomotionEvent::None;
	}

	bool IsHeavyLand(double FallSpeedCmS, const FLocomotionLimits& L) { return std::fabs(FallSpeedCmS) >= L.HeavyLandSpeed; }

	FStrideWarp StrideWarp(double SpeedCmS, double ClipSpeedCmS, double MinRate, double MaxRate)
	{
		if (ClipSpeedCmS <= 1e-6 || SpeedCmS <= 1e-6) return {};
		const double Ratio = SpeedCmS / ClipSpeedCmS;
		const double Rate = Clamp(Ratio, MinRate, MaxRate);
		return {Rate, Clamp(Ratio / Rate, 0.5, 1.5)};
	}

	FLean LeanFromAcceleration(double SidewaysAccel, double ForwardAccel, double SpeedCmS, double MaxRollDeg, double MaxPitchDeg)
	{
		// Standing still, a change of input is not a lean; it grows with speed up to a jog.
		const double SpeedShare = Clamp(SpeedCmS / 300.0, 0.0, 1.0);
		const double Roll = Deg(std::atan(SidewaysAccel / Gravity)) * SpeedShare;
		const double Pitch = Deg(std::atan(ForwardAccel / Gravity)) * 0.5 * SpeedShare;
		return {Clamp(Roll, -MaxRollDeg, MaxRollDeg), Clamp(Pitch, -MaxPitchDeg, MaxPitchDeg)};
	}

	// ---------------------------------------------------------------- IK

	FTwoBoneResult SolveTwoBoneIK(const FV3& Root, const FV3& Mid, const FV3& End, const FV3& Target, const FV3& Pole)
	{
		const double A = Length(Sub(Mid, Root));
		const double B = Length(Sub(End, Mid));
		FTwoBoneResult Out{Mid, End, true};
		if (A < 1e-6 || B < 1e-6) return Out;

		FV3 ToTarget = Sub(Target, Root);
		double D = Length(ToTarget);
		FV3 Dir = D > 1e-6 ? Scale(ToTarget, 1.0 / D) : Normal(Sub(End, Root));
		if (Length(Dir) < 0.5) Dir = {1.0, 0.0, 0.0};

		const double Reach = A + B;
		const double Shortest = std::fabs(A - B);
		Out.bReached = D <= Reach + 1e-6 && D >= Shortest - 1e-6;
		D = Clamp(D, Shortest + 1e-4, Reach - 1e-4);

		// The bend goes towards the pole, at right angles to the root-target line.
		auto Perp = [&](const FV3& V) { return Sub(V, Scale(Dir, Dot(V, Dir))); };
		FV3 Bend = Normal(Perp(Sub(Pole, Root)));
		if (Length(Bend) < 0.5) Bend = Normal(Perp(Sub(Mid, Root)));
		if (Length(Bend) < 0.5) Bend = Normal(Cross(Dir, std::fabs(Dir.Z) < 0.9 ? FV3{0, 0, 1} : FV3{0, 1, 0}));

		const double CosA = Clamp((A * A + D * D - B * B) / (2.0 * A * D), -1.0, 1.0);
		const double SinA = std::sqrt(std::max(0.0, 1.0 - CosA * CosA));
		Out.Mid = Add(Root, Add(Scale(Dir, A * CosA), Scale(Bend, A * SinA)));
		Out.End = Add(Root, Scale(Dir, D));
		return Out;
	}

	void FootAnglesFromNormal(const FV3& Normal, double& OutPitchDeg, double& OutRollDeg)
	{
		const double Z = std::max(Normal.Z, 1e-3);
		// Ground rising ahead tilts the normal backwards (-X) and lifts the toes (positive pitch).
		OutPitchDeg = Deg(std::atan2(-Normal.X, Z));
		OutRollDeg = Deg(std::atan2(Normal.Y, Z));
	}

	FFootPlacement PlaceFeet(const FFootTrace& Left, const FFootTrace& Right, double CapsuleBaseZ, double SpeedCmS, bool bOnGround,
		double MaxStepCm, double FadeFromSpeed)
	{
		FFootPlacement Out;
		if (!bOnGround)
		{
			Out.Alpha = 0.0;
			return Out;
		}
		auto Offset = [&](const FFootTrace& T) {
			if (!T.bHit) return 0.0;
			const double O = T.GroundZ - CapsuleBaseZ;
			return std::fabs(O) > MaxStepCm ? 0.0 : O;
		};
		const double L = Offset(Left);
		const double R = Offset(Right);
		Out.PelvisOffsetZ = std::min(0.0, std::min(L, R));
		Out.LeftOffsetZ = L;
		Out.RightOffsetZ = R;
		if (Left.bHit) FootAnglesFromNormal(Left.GroundNormal, Out.LeftPitchDeg, Out.LeftRollDeg);
		if (Right.bHit) FootAnglesFromNormal(Right.GroundNormal, Out.RightPitchDeg, Out.RightRollDeg);
		// Clamp to what an ankle does.
		Out.LeftPitchDeg = Clamp(Out.LeftPitchDeg, -30.0, 30.0);
		Out.RightPitchDeg = Clamp(Out.RightPitchDeg, -30.0, 30.0);
		Out.LeftRollDeg = Clamp(Out.LeftRollDeg, -20.0, 20.0);
		Out.RightRollDeg = Clamp(Out.RightRollDeg, -20.0, 20.0);
		Out.Alpha = FadeFromSpeed > 0.0 ? Clamp((FadeFromSpeed - SpeedCmS) / (FadeFromSpeed * 0.4), 0.0, 1.0) : 1.0;
		return Out;
	}

	// ---------------------------------------------------------------- look-at

	FLookAt SpreadLookAt(double YawDeg, double PitchDeg, const FLookAtLimits& L)
	{
		FLookAt Out;
		const double Yaw = Wrap180(YawDeg);
		const double AbsYaw = std::fabs(Yaw);
		if (AbsYaw >= L.FadeToDeg) return Out;
		Out.Weight = AbsYaw <= L.FadeFromDeg ? 1.0 : (L.FadeToDeg - AbsYaw) / (L.FadeToDeg - L.FadeFromDeg);

		const double Capacity = L.SpineYawDeg + L.NeckYawDeg + L.HeadYawDeg;
		const double Turn = Clamp(Yaw, -Capacity, Capacity);
		Out.SpineYawDeg = Turn * (L.SpineYawDeg / Capacity) * Out.Weight;
		Out.NeckYawDeg = Turn * (L.NeckYawDeg / Capacity) * Out.Weight;
		Out.HeadYawDeg = Turn * (L.HeadYawDeg / Capacity) * Out.Weight;
		Out.HeadPitchDeg = Clamp(PitchDeg, -L.HeadPitchDownDeg, L.HeadPitchUpDeg) * Out.Weight;
		return Out;
	}

	// ---------------------------------------------------------------- body state

	FBodyPose BodyPoseFrom(const FBodyInput& In)
	{
		FBodyPose P;
		const double Spent = 1.0 - Clamp(In.StaminaShare, 0.0, 1.0);
		const double Wet = Clamp(In.Wetness, 0.0, 1.0);
		P.BreathsPerMinute = Clamp(14.0 + 26.0 * Spent + (In.bExerting ? 8.0 : 0.0), 10.0, 44.0);
		P.BreathDepth = Clamp(0.25 + 0.6 * Spent + (In.bExerting ? 0.15 : 0.0), 0.0, 1.0);
		// Mumbai is warm: being soaked only makes people shiver once the air drops below 24 C.
		P.Shiver = Clamp(Wet * Clamp((24.0 - In.AirTemperatureC) / 10.0, 0.0, 1.0) + Clamp((12.0 - In.AirTemperatureC) / 10.0, 0.0, 1.0), 0.0, 1.0);
		P.Slump = Clamp(Clamp(In.Tiredness, 0.0, 1.0) * 0.8 + (In.StaminaShare < 0.2 ? 0.2 : 0.0), 0.0, 1.0);
		P.Limp = In.bInjured ? 1.0 : 0.0;
		P.HeatFidget = Clamp((In.AirTemperatureC - 32.0) / 8.0, 0.0, 1.0) * (1.0 - Wet);
		return P;
	}

	double BreathAt(const FBodyPose& Pose, double Seconds)
	{
		const double Phase = 2.0 * Pi * (Pose.BreathsPerMinute / 60.0) * Seconds;
		return Pose.BreathDepth * (0.5 + 0.5 * std::sin(Phase));
	}

	// ---------------------------------------------------------------- hit reactions

	FHitReaction AddHit(const FHitReaction& Now, const FV3& FromDirection, double Strength, double MaxDeg)
	{
		FHitReaction Out = Now;
		const FV3 D = Normal(FromDirection);
		const double S = Clamp(Strength, 0.0, 1.0) * MaxDeg;
		// A hit from the front rocks the body back; from the right pushes it left and turns it away.
		Out.Pitch.Value = Clamp(Out.Pitch.Value - D.X * S, -MaxDeg, MaxDeg);
		Out.Roll.Value = Clamp(Out.Roll.Value - D.Y * S, -MaxDeg, MaxDeg);
		Out.Yaw.Value = Clamp(Out.Yaw.Value + D.Y * S * 0.5, -MaxDeg, MaxDeg);
		return Out;
	}

	FHitReaction StepHitReaction(const FHitReaction& Now, double DeltaSeconds, double FrequencyHz, double Damping)
	{
		return {StepBouncySpring(Now.Pitch, 0.0, FrequencyHz, Damping, DeltaSeconds), StepBouncySpring(Now.Roll, 0.0, FrequencyHz, Damping, DeltaSeconds),
			StepBouncySpring(Now.Yaw, 0.0, FrequencyHz, Damping, DeltaSeconds)};
	}

	// ---------------------------------------------------------------- vehicles

	double TwoWheelerLeanDeg(double SpeedCmS, double YawRateDegS, double MaxLeanDeg)
	{
		const double V = SpeedCmS / 100.0;
		const double W = Rad(YawRateDegS);
		return Clamp(Deg(std::atan(V * W / 9.80665)), -MaxLeanDeg, MaxLeanDeg);
	}

	double RiderBodyLeanDeg(double BikeLeanDeg, double Extra) { return BikeLeanDeg * (1.0 + Extra); }

	void SteeringWheelHands(double SteerDeg, double RadiusCm, FV3& OutLeft, FV3& OutRight)
	{
		// Ten to two; the hands follow the rim a quarter turn, then the clip shuffles them.
		const double S = Clamp(SteerDeg, -90.0, 90.0);
		const double LeftAngle = Rad(150.0 - S);
		const double RightAngle = Rad(30.0 - S);
		OutLeft = {0.0, RadiusCm * std::cos(LeftAngle), RadiusCm * std::sin(LeftAngle)};
		OutRight = {0.0, RadiusCm * std::cos(RightAngle), RadiusCm * std::sin(RightAngle)};
	}

	FLean CabinSway(double SidewaysAccel, double ForwardAccel)
	{
		// Bodies sway away from the turn and back under acceleration.
		return {Clamp(-SidewaysAccel / Gravity * 10.0, -6.0, 6.0), Clamp(-ForwardAccel / Gravity * 6.0, -4.0, 4.0)};
	}

	// ---------------------------------------------------------------- level of detail

	FAnimLod AnimLodFor(const FAnimLodInput& In)
	{
		FAnimLod L;
		const bool bHigh = In.Tier != EAnimTier::Standard;
		const bool bUltra = In.Tier == EAnimTier::Ultra;
		if (In.bLocallyControlled || In.bInStoryScene)
		{
			L.UpdateEvery = 1;
			L.bMotionMatching = true;
			L.bFootIK = true;
			L.bLookAt = true;
			L.bProceduralBody = true;
			L.bHitReactions = true;
			L.bClothSim = bUltra;
			L.bFacial = In.bInStoryScene || bHigh;
			return L;
		}
		if (!In.bOnScreen)
		{
			L.UpdateEvery = 8;
			return L;
		}
		if (In.DistanceM < 15.0)
		{
			L.UpdateEvery = 1;
			L.bMotionMatching = bHigh;
			L.bFootIK = bHigh;
			L.bLookAt = true;
			L.bProceduralBody = true;
			L.bHitReactions = true;
			L.bClothSim = bUltra && In.DistanceM < 10.0;
			L.bFacial = bUltra && In.DistanceM < 8.0;
		}
		else if (In.DistanceM < 40.0)
		{
			L.UpdateEvery = bHigh ? 2 : 3;
			L.bMotionMatching = bUltra;
			L.bFootIK = bUltra;
			L.bLookAt = bHigh;
			L.bProceduralBody = true;
			L.bHitReactions = true;
		}
		else if (In.DistanceM < 80.0)
		{
			L.UpdateEvery = 4;
		}
		else
		{
			L.UpdateEvery = 8;
		}
		return L;
	}

	// ---------------------------------------------------------------- catalogue

	const FAnimDef* FindAnim(const std::string& Id, const std::vector<FAnimDef>& Defs)
	{
		for (const FAnimDef& D : Defs)
			if (D.Id == Id) return &D;
		return nullptr;
	}

	EActionAnimError CanStartAction(const std::string& Id, const std::vector<FAnimDef>& Defs, const FActionContext& C)
	{
		const FAnimDef* Def = FindAnim(Id, Defs);
		if (!Def) return EActionAnimError::Unknown;
		if (C.bDowned && Def->Set != "injury") return EActionAnimError::Downed;
		if (!C.bFromServerEvent && !Def->bPlayerCanRequest) return EActionAnimError::NotRequestable;
		if (C.bInVehicle && !Def->bAllowedInVehicle) return EActionAnimError::InVehicle;
		if (C.bBusy && Def->Slot == "FullBody") return EActionAnimError::Busy;
		return EActionAnimError::Ok;
	}
}
