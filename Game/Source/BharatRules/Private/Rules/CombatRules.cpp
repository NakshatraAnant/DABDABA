// Copyright [Working title]. All rights reserved.

#include "Rules/CombatRules.h"

#include <cstring>

namespace bharat::rules
{
	namespace
	{
		constexpr double Pi = 3.14159265358979323846;

		double Max0(double V) { return V > 0.0 ? V : 0.0; }

		// Small integer hash (a variant of the "lowbias32" mixer) so the recoil pattern is the same on every platform.
		std::uint32_t Mix(std::uint32_t X)
		{
			X ^= X >> 16;
			X *= 0x7feb352du;
			X ^= X >> 15;
			X *= 0x846ca68bu;
			X ^= X >> 16;
			return X;
		}

		double SignedUnit(std::uint32_t Hash)
		{
			// Map to [-1, 1].
			return static_cast<double>(Hash) / 4294967295.0 * 2.0 - 1.0;
		}

		double DistancePointSegment(const FVec3& P, const FVec3& A, const FVec3& B)
		{
			const FVec3 AB = B - A;
			const double Len2 = AB.Dot(AB);
			const double T = Len2 > 0.0 ? Clamp((P - A).Dot(AB) / Len2, 0.0, 1.0) : 0.0;
			return (P - (A + AB * T)).Length();
		}

		double SphereHit(const FVec3& Origin, const FVec3& Dir, const FVec3& Center, double Radius)
		{
			const FVec3 OC = Origin - Center;
			const double B = Dir.Dot(OC);
			const double C = OC.Dot(OC) - Radius * Radius;
			const double H = B * B - C;
			if (H < 0.0)
			{
				return -1.0;
			}
			return -B - std::sqrt(H);
		}
	}

	bool ParseWeaponClass(const char* Text, EWeaponClass& OutClass)
	{
		if (!Text)
		{
			return false;
		}
		if (std::strcmp(Text, "handgun") == 0) { OutClass = EWeaponClass::Handgun; return true; }
		if (std::strcmp(Text, "shotgun") == 0) { OutClass = EWeaponClass::Shotgun; return true; }
		if (std::strcmp(Text, "smg") == 0) { OutClass = EWeaponClass::Smg; return true; }
		if (std::strcmp(Text, "rifle") == 0) { OutClass = EWeaponClass::Rifle; return true; }
		return false;
	}

	double FBodyMultipliers::For(EBodyRegion Region) const
	{
		switch (Region)
		{
		case EBodyRegion::Head: return Head;
		case EBodyRegion::Torso: return Torso;
		case EBodyRegion::Arm: return Arm;
		case EBodyRegion::Leg: return Leg;
		}
		return Torso;
	}

	double ShotIntervalS(const FFirearmStats& Stats)
	{
		return Stats.Rpm > 0.0 ? 60.0 / Stats.Rpm : 1.0;
	}

	double FalloffMultiplier(const FFirearmStats& Stats, double DistanceM)
	{
		if (DistanceM < 0.0 || DistanceM > Stats.MaxRangeM)
		{
			return 0.0;
		}
		if (DistanceM <= Stats.FalloffStartM)
		{
			return 1.0;
		}
		const double Span = Stats.MaxRangeM - Stats.FalloffStartM;
		const double MinMul = Clamp(Stats.FalloffMinPercent, 0.0, 100.0) / 100.0;
		if (Span <= 0.0)
		{
			return MinMul;
		}
		const double T = Clamp((DistanceM - Stats.FalloffStartM) / Span, 0.0, 1.0);
		return 1.0 - (1.0 - MinMul) * T;
	}

	FHitOutcome ResolveFirearmHit(const FFirearmStats& Stats, double DistanceM, EBodyRegion Region, const FArmourState& Armour,
		const FArmourRules& ArmourRules, const FBodyMultipliers& Multipliers, double PenetrationDamageScale, const FInjuryTuning& Injury)
	{
		FHitOutcome Out;
		const double Falloff = FalloffMultiplier(Stats, DistanceM);
		if (Falloff <= 0.0 || PenetrationDamageScale <= 0.0)
		{
			return Out;
		}
		double Damage = Stats.Damage * Falloff * Clamp(PenetrationDamageScale, 0.0, 1.0) * Multipliers.For(Region);

		const bool bCovered = (ArmourRules.CoveredRegionsMask & RegionBit(Region)) != 0;
		if (bCovered && Armour.Protects())
		{
			Out.bArmourInvolved = true;
			Out.ArmourDurabilityLoss = ArmourRules.DurabilityLossPerHit[static_cast<std::size_t>(Stats.Class)];
			if ((ArmourRules.StoppedClassesMask & ClassBit(Stats.Class)) != 0)
			{
				Out.bStoppedByArmour = true;
				Damage *= Clamp(ArmourRules.StoppedBluntPercent, 0.0, 100.0) / 100.0;
			}
			else
			{
				Damage *= 1.0 - Clamp(ArmourRules.UnstoppedReductionPercent, 0.0, 100.0) / 100.0;
			}
		}

		Out.Damage = Damage;
		// A round that gets through skin always bleeds; a stopped one is blunt trauma only.
		Out.BleedChance = Out.bStoppedByArmour ? 0.0 : 1.0;
		if (!Out.bStoppedByArmour && (Region == EBodyRegion::Arm || Region == EBodyRegion::Leg) && Injury.LimbFractureDamageRef > 0.0)
		{
			Out.FractureChance = Clamp(Damage / Injury.LimbFractureDamageRef, 0.0, 1.0);
		}
		return Out;
	}

	FHitOutcome ResolveMeleeHit(double Damage, EBodyRegion Region, const FBodyMultipliers& Multipliers, double BleedChancePercent,
		double FractureChancePercent)
	{
		FHitOutcome Out;
		Out.Damage = Max0(Damage) * Multipliers.For(Region);
		Out.BleedChance = Clamp(BleedChancePercent, 0.0, 100.0) / 100.0;
		Out.FractureChance = Clamp(FractureChancePercent, 0.0, 100.0) / 100.0;
		return Out;
	}

	void WearArmour(FArmourState& Armour, const FHitOutcome& Outcome)
	{
		if (Outcome.bArmourInvolved)
		{
			Armour.Durability = Max0(Armour.Durability - Outcome.ArmourDurabilityLoss);
		}
	}

	FTimeToDown TimeToDown(const FFirearmStats& Stats, double DistanceM, EBodyRegion Region, FArmourState Armour,
		const FArmourRules& ArmourRules, const FBodyMultipliers& Multipliers, double HealthMax)
	{
		FTimeToDown Out;
		double Health = HealthMax;
		const int Pellets = Stats.Pellets > 0 ? Stats.Pellets : 1;
		constexpr int MaxShots = 1000;
		for (int Shot = 1; Shot <= MaxShots; ++Shot)
		{
			double ShotDamage = 0.0;
			for (int Pellet = 0; Pellet < Pellets; ++Pellet)
			{
				const FHitOutcome Hit = ResolveFirearmHit(Stats, DistanceM, Region, Armour, ArmourRules, Multipliers);
				WearArmour(Armour, Hit);
				ShotDamage += Hit.Damage;
			}
			if (ShotDamage <= 0.0)
			{
				return {};
			}
			Health -= ShotDamage;
			// Compare with a small epsilon so 2 x 50 on 100 health counts as down, as the design intends.
			if (Health <= 1e-9)
			{
				Out.Shots = Shot;
				const int Magazine = Stats.Magazine > 0 ? Stats.Magazine : 1;
				const int Reloads = (Shot - 1) / Magazine;
				const double ReloadTime = Stats.bReloadPerRound ? Stats.ReloadS * Magazine : Stats.ReloadS;
				Out.Seconds = (Shot - 1 - Reloads) * ShotIntervalS(Stats) + Reloads * ReloadTime;
				return Out;
			}
		}
		return {};
	}

	FVec3 Lerp(const FVec3& A, const FVec3& B, double T)
	{
		return A + (B - A) * T;
	}

	FProjectile StepProjectile(const FProjectile& In, double DeltaS, double GravityZ)
	{
		FProjectile Out = In;
		const FVec3 Gravity{0.0, 0.0, GravityZ};
		Out.Position = In.Position + In.Velocity * DeltaS + Gravity * (0.5 * DeltaS * DeltaS);
		Out.Velocity = In.Velocity + Gravity * DeltaS;
		Out.TimeS = In.TimeS + DeltaS;
		Out.TravelledM = In.TravelledM + (Out.Position - In.Position).Length();
		return Out;
	}

	double TravelTimeS(double MuzzleVelocityMps, double DistanceM)
	{
		return MuzzleVelocityMps > 0.0 ? Max0(DistanceM) / MuzzleVelocityMps : 0.0;
	}

	double DropAtDistanceM(double MuzzleVelocityMps, double DistanceM, double GravityZ)
	{
		const double T = TravelTimeS(MuzzleVelocityMps, DistanceM);
		return 0.5 * std::fabs(GravityZ) * T * T;
	}

	FPenetration Penetrate(double RemainingMm, double InitialMm, double MaterialMm)
	{
		FPenetration Out;
		if (RemainingMm > MaterialMm && InitialMm > 0.0)
		{
			Out.bPassesThrough = true;
			Out.RemainingMm = RemainingMm - MaterialMm;
			Out.DamageScale = Clamp(Out.RemainingMm / InitialMm, 0.0, 1.0);
		}
		return Out;
	}

	double SegmentCapsuleHit(const FVec3& A, const FVec3& B, const FVec3& CapsuleCenter, double HalfHeight, double Radius)
	{
		const FVec3 Seg = B - A;
		const double Len = Seg.Length();
		const double Core = Max0(HalfHeight - Radius);
		const FVec3 Pa = CapsuleCenter - FVec3{0.0, 0.0, Core};
		const FVec3 Pb = CapsuleCenter + FVec3{0.0, 0.0, Core};
		if (DistancePointSegment(A, Pa, Pb) <= Radius)
		{
			return 0.0;
		}
		if (Len <= 0.0)
		{
			return -1.0;
		}
		const FVec3 Rd = Seg * (1.0 / Len);

		// Inigo Quilez's capsule intersection, with the ray direction normalised.
		const FVec3 Ba = Pb - Pa;
		const FVec3 Oa = A - Pa;
		const double Baba = Ba.Dot(Ba);
		const double Bard = Ba.Dot(Rd);
		const double Baoa = Ba.Dot(Oa);
		const double Rdoa = Rd.Dot(Oa);
		const double Oaoa = Oa.Dot(Oa);
		double T = -1.0;
		const double Qa = Baba - Bard * Bard;
		if (Baba <= 0.0 || Qa <= 1e-12)
		{
			// Degenerate capsule (a sphere) or a ray parallel to the axis: only the caps can be hit first.
			const double T1 = SphereHit(A, Rd, Pa, Radius);
			const double T2 = SphereHit(A, Rd, Pb, Radius);
			if (T1 >= 0.0 && (T2 < 0.0 || T1 < T2)) T = T1;
			else if (T2 >= 0.0) T = T2;
		}
		else
		{
			const double Qb = Baba * Rdoa - Baoa * Bard;
			const double Qc = Baba * Oaoa - Baoa * Baoa - Radius * Radius * Baba;
			const double H = Qb * Qb - Qa * Qc;
			if (H >= 0.0)
			{
				const double Tc = (-Qb - std::sqrt(H)) / Qa;
				const double Y = Baoa + Tc * Bard;
				if (Y > 0.0 && Y < Baba)
				{
					T = Tc;
				}
				else
				{
					T = SphereHit(A, Rd, Y <= 0.0 ? Pa : Pb, Radius);
				}
			}
		}
		if (T < 0.0 || T > Len)
		{
			return -1.0;
		}
		return T / Len;
	}

	FBodyHit ClassifyBodyHit(double HeightFraction, double LateralFraction)
	{
		FBodyHit Out;
		Out.bLeft = LateralFraction < 0.0;
		if (HeightFraction >= 0.86)
		{
			Out.Region = EBodyRegion::Head;
		}
		else if (HeightFraction < 0.48)
		{
			Out.Region = EBodyRegion::Leg;
		}
		else if (std::fabs(LateralFraction) >= 0.62)
		{
			Out.Region = EBodyRegion::Arm;
		}
		else
		{
			Out.Region = EBodyRegion::Torso;
		}
		return Out;
	}

	double ClampRewindTime(double ServerNow, double ClientShotTime, double MaxRewind)
	{
		return Clamp(ClientShotTime, ServerNow - MaxRewind, ServerNow);
	}

	const FTimedPosition& FPositionHistory::At(int IndexFromOldest) const
	{
		const int Oldest = (Head - Count + Capacity) % Capacity;
		return Samples[static_cast<std::size_t>((Oldest + IndexFromOldest) % Capacity)];
	}

	void FPositionHistory::Record(double TimeS, const FVec3& Position, double YawDeg)
	{
		if (Count > 0 && TimeS < At(Count - 1).TimeS)
		{
			return; // keep the ring sorted by time
		}
		Samples[static_cast<std::size_t>(Head)] = {TimeS, Position, YawDeg};
		Head = (Head + 1) % Capacity;
		Count = Count < Capacity ? Count + 1 : Capacity;
	}

	bool FPositionHistory::Sample(double TimeS, FTimedPosition& Out) const
	{
		if (Count == 0)
		{
			return false;
		}
		if (TimeS <= At(0).TimeS)
		{
			Out = At(0);
			return true;
		}
		if (TimeS >= At(Count - 1).TimeS)
		{
			Out = At(Count - 1);
			return true;
		}
		for (int Index = 1; Index < Count; ++Index)
		{
			const FTimedPosition& Next = At(Index);
			if (Next.TimeS >= TimeS)
			{
				const FTimedPosition& Prev = At(Index - 1);
				const double Span = Next.TimeS - Prev.TimeS;
				const double T = Span > 0.0 ? (TimeS - Prev.TimeS) / Span : 1.0;
				double YawDelta = std::fmod(Next.YawDeg - Prev.YawDeg + 540.0, 360.0) - 180.0;
				Out.TimeS = TimeS;
				Out.Position = Lerp(Prev.Position, Next.Position, T);
				Out.YawDeg = Prev.YawDeg + YawDelta * T;
				return true;
			}
		}
		Out = At(Count - 1);
		return true;
	}

	bool TryConsumeShot(FFireRateValidator& Validator, double Rpm, double NowS, double BurstCapacity)
	{
		const double Capacity = BurstCapacity >= 1.0 ? BurstCapacity : 1.0;
		if (!Validator.bStarted)
		{
			Validator.bStarted = true;
			Validator.Tokens = Capacity;
		}
		else
		{
			const double Elapsed = Max0(NowS - Validator.LastTimeS);
			Validator.Tokens = std::fmin(Capacity, Validator.Tokens + Elapsed * Max0(Rpm) / 60.0);
		}
		Validator.LastTimeS = NowS;
		if (Validator.Tokens >= 1.0 - 1e-6)
		{
			Validator.Tokens -= 1.0;
			return true;
		}
		return false;
	}

	FRecoilKick RecoilKickForShot(const FFirearmStats& Stats, int ShotIndex, std::uint32_t Seed)
	{
		const int Index = ShotIndex > 0 ? ShotIndex : 0;
		const double Climb = 1.0 + 0.05 * static_cast<double>(Index < 10 ? Index : 10);
		const std::uint32_t Hash = Mix(Seed ^ Mix(static_cast<std::uint32_t>(Index) + 0x9e3779b9u));
		return {Stats.RecoilVerticalDeg * Climb, Stats.RecoilHorizontalDeg * SignedUnit(Hash)};
	}

	void RecoverRecoil(FRecoilState& State, const FFirearmStats& Stats, double DeltaS)
	{
		const double Magnitude = std::sqrt(State.PitchDeg * State.PitchDeg + State.YawDeg * State.YawDeg);
		const double Recovered = Max0(Stats.RecoilRecoveryDegPerS) * Max0(DeltaS);
		if (Magnitude <= Recovered || Magnitude <= 0.0)
		{
			State.PitchDeg = 0.0;
			State.YawDeg = 0.0;
			return;
		}
		const double Scale = (Magnitude - Recovered) / Magnitude;
		State.PitchDeg *= Scale;
		State.YawDeg *= Scale;
	}

	void ApplyShotRecoil(FRecoilState& State, const FFirearmStats& Stats, double NowS, std::uint32_t Seed)
	{
		if (State.LastShotS >= 0.0)
		{
			RecoverRecoil(State, Stats, NowS - State.LastShotS);
			if (State.PitchDeg == 0.0 && State.YawDeg == 0.0)
			{
				State.ShotIndex = 0;
			}
		}
		const FRecoilKick Kick = RecoilKickForShot(Stats, State.ShotIndex, Seed);
		State.PitchDeg += Kick.PitchDeg;
		State.YawDeg += Kick.YawDeg;
		++State.ShotIndex;
		State.LastShotS = NowS;
	}

	double AllowedAimDeviationDeg(const FFirearmStats& Stats, bool bAiming, const FRecoilState& Recoil, double ToleranceDeg)
	{
		const double Spread = bAiming ? Stats.SpreadAdsDeg : Stats.SpreadHipDeg;
		const double RecoilDeg = std::sqrt(Recoil.PitchDeg * Recoil.PitchDeg + Recoil.YawDeg * Recoil.YawDeg);
		return Max0(Spread) + RecoilDeg + Max0(ToleranceDeg);
	}

	double AngleBetweenDeg(const FVec3& A, const FVec3& B)
	{
		const double La = A.Length();
		const double Lb = B.Length();
		if (La <= 0.0 || Lb <= 0.0)
		{
			return 180.0;
		}
		return std::acos(Clamp(A.Dot(B) / (La * Lb), -1.0, 1.0)) * 180.0 / Pi;
	}

	const char* ShotVerdictName(EShotVerdict Verdict)
	{
		switch (Verdict)
		{
		case EShotVerdict::Accepted: return "accepted";
		case EShotVerdict::NoAmmo: return "no_ammo";
		case EShotVerdict::FireRate: return "fire_rate";
		case EShotVerdict::OutOfRange: return "out_of_range";
		case EShotVerdict::NoLineOfSight: return "no_line_of_sight";
		case EShotVerdict::AimDeviation: return "aim_deviation";
		case EShotVerdict::MuzzleTooFar: return "muzzle_too_far";
		case EShotVerdict::SafeZone: return "safe_zone";
		case EShotVerdict::Reloading: return "reloading";
		}
		return "unknown";
	}

	bool IsWithinRange(const FFirearmStats& Stats, double DistanceM)
	{
		return DistanceM >= 0.0 && DistanceM <= Stats.MaxRangeM;
	}

	bool IsMeleeInReach(double RangeCm, double DistanceCm, double ToleranceCm)
	{
		return DistanceCm >= 0.0 && DistanceCm <= RangeCm + Max0(ToleranceCm);
	}

	ECarryVerdict EvaluateCarry(const FCarryFacts& Facts)
	{
		if (Facts.bPoliceIssue)
		{
			return (Facts.bIsPolice && Facts.bOnDuty && Facts.PoliceRank >= Facts.MinPoliceRank) ? ECarryVerdict::Allowed : ECarryVerdict::PoliceOnly;
		}
		if (!Facts.bCivilianLicensable)
		{
			return ECarryVerdict::Prohibited;
		}
		return Facts.bHasWeaponLicence ? ECarryVerdict::Allowed : ECarryVerdict::Unlicensed;
	}

	FRecoilKick AimAssistPull(const FAimAssistInput& Input)
	{
		const double Angle = std::sqrt(Input.YawErrorDeg * Input.YawErrorDeg + Input.PitchErrorDeg * Input.PitchErrorDeg);
		if (Input.Strength <= 0.0 || Input.DeltaS <= 0.0 || Angle <= 0.0 || Angle > Input.ConeDeg || Input.DistanceM > Input.MaxDistanceM)
		{
			return {};
		}
		const double Step = Input.PullDegPerS * Clamp(Input.Strength, 0.0, 1.0) * Input.DeltaS;
		const double Fraction = Clamp(Step / Angle, 0.0, 1.0);
		return {Input.PitchErrorDeg * Fraction, Input.YawErrorDeg * Fraction};
	}
}
