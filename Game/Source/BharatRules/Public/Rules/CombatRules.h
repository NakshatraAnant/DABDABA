// Copyright [Working title]. All rights reserved.
//
// Combat rules (docs/01_Game_design.md "Combat", docs/02_Technical_design.md "Anti-cheat", DECISIONS.md D-027).
// Engine-free: the Unreal combat code feeds these functions numbers read from weapons.json and acts on the result,
// so damage, falloff, penetration and hit validation are tested natively and behave the same on the server.
// Units: metres, seconds, degrees, millimetres of steel-equivalent armour.

#pragma once

#include "Rules/RulesCommon.h"

#include <array>
#include <cstdint>

namespace bharat::rules
{
	enum class EWeaponClass : int
	{
		Handgun,
		Shotgun,
		Smg,
		Rifle
	};
	constexpr int WeaponClassCount = 4;

	/** Body regions as weapons.json multiplies them (arms and legs share one multiplier per side). */
	enum class EBodyRegion : int
	{
		Head,
		Torso,
		Arm,
		Leg
	};

	/** Parses a weapons.json class string ("handgun", "shotgun", "smg", "rifle"). Returns false for anything else. */
	bool ParseWeaponClass(const char* Text, EWeaponClass& OutClass);

	constexpr unsigned RegionBit(EBodyRegion Region) { return 1u << static_cast<int>(Region); }
	constexpr unsigned ClassBit(EWeaponClass Class) { return 1u << static_cast<int>(Class); }

	struct FBodyMultipliers
	{
		double Head = 3.0;
		double Torso = 1.0;
		double Arm = 0.6;
		double Leg = 0.7;

		double For(EBodyRegion Region) const;
	};

	/** weapons.json "armour". */
	struct FArmourRules
	{
		unsigned CoveredRegionsMask = RegionBit(EBodyRegion::Torso);
		unsigned StoppedClassesMask = ClassBit(EWeaponClass::Handgun);
		/** Share of a stopped round's damage that still lands as blunt trauma. */
		double StoppedBluntPercent = 15.0;
		/** Reduction for rounds the vest does not stop (D-502: rifles, and also SMG and buckshot). */
		double UnstoppedReductionPercent = 50.0;
		double MaxDurability = 100.0;
		std::array<double, WeaponClassCount> DurabilityLossPerHit{{12.0, 18.0, 10.0, 25.0}};
	};

	struct FArmourState
	{
		bool bWorn = false;
		double Durability = 0.0;

		bool Protects() const { return bWorn && Durability > 0.0; }
	};

	/** One weapons.json "firearms" row, reduced to what the rules need. */
	struct FFirearmStats
	{
		EWeaponClass Class = EWeaponClass::Handgun;
		double Damage = 0.0;
		int Pellets = 1;
		int Magazine = 1;
		double ReloadS = 1.0;
		bool bReloadPerRound = false;
		double Rpm = 60.0;
		double MuzzleVelocityMps = 300.0;
		double EffectiveRangeM = 50.0;
		double MaxRangeM = 100.0;
		double FalloffStartM = 25.0;
		double FalloffMinPercent = 60.0;
		double RecoilVerticalDeg = 1.0;
		double RecoilHorizontalDeg = 0.5;
		double RecoilRecoveryDegPerS = 8.0;
		double SpreadHipDeg = 2.0;
		double SpreadAdsDeg = 0.5;
		double PenetrationMmSteel = 2.0;
	};

	/** Seconds between shots at the weapon's rate of fire. */
	double ShotIntervalS(const FFirearmStats& Stats);

	/**
	 * Damage multiplier for distance (D-501): 1.0 up to falloff_start_m, then linear down to falloff_min_percent at
	 * max_range_m. Beyond max_range_m a round does no damage (and the hit is rejected by validation).
	 */
	double FalloffMultiplier(const FFirearmStats& Stats, double DistanceM);

	/** Tunables for injuries from hits that the tables do not list (remote config, D-503). */
	struct FInjuryTuning
	{
		/** Limb-hit damage that makes a fracture certain; smaller hits scale linearly. */
		double LimbFractureDamageRef = 50.0;
	};

	struct FHitOutcome
	{
		double Damage = 0.0;
		bool bStoppedByArmour = false;
		bool bArmourInvolved = false;
		double ArmourDurabilityLoss = 0.0;
		double BleedChance = 0.0;
		double FractureChance = 0.0;
	};

	/**
	 * Resolves one projectile (one pellet for shotguns) landing on a body region. PenetrationDamageScale is below 1
	 * when the round passed through a car door or similar on the way (see Penetrate).
	 */
	FHitOutcome ResolveFirearmHit(const FFirearmStats& Stats, double DistanceM, EBodyRegion Region, const FArmourState& Armour,
		const FArmourRules& ArmourRules, const FBodyMultipliers& Multipliers, double PenetrationDamageScale = 1.0,
		const FInjuryTuning& Injury = {});

	/** Melee hit: no falloff and no armour (vests are ballistic). Chances are the melee row's percentages. */
	FHitOutcome ResolveMeleeHit(double Damage, EBodyRegion Region, const FBodyMultipliers& Multipliers, double BleedChancePercent,
		double FractureChancePercent);

	/** Applies an outcome's durability loss to the armour. */
	void WearArmour(FArmourState& Armour, const FHitOutcome& Outcome);

	struct FTimeToDown
	{
		int Shots = 0;
		double Seconds = 0.0;
	};

	/**
	 * Shots (all pellets landing for shotguns) and seconds to take HealthMax to zero on one region at one distance,
	 * including armour wear and reloads. Returns Shots = 0 when the weapon can never down the target there.
	 */
	FTimeToDown TimeToDown(const FFirearmStats& Stats, double DistanceM, EBodyRegion Region, FArmourState Armour,
		const FArmourRules& ArmourRules, const FBodyMultipliers& Multipliers, double HealthMax);

	// ---------------------------------------------------------------- Ballistics

	struct FVec3
	{
		double X = 0.0;
		double Y = 0.0;
		double Z = 0.0;

		FVec3 operator+(const FVec3& O) const { return {X + O.X, Y + O.Y, Z + O.Z}; }
		FVec3 operator-(const FVec3& O) const { return {X - O.X, Y - O.Y, Z - O.Z}; }
		FVec3 operator*(double S) const { return {X * S, Y * S, Z * S}; }
		double Dot(const FVec3& O) const { return X * O.X + Y * O.Y + Z * O.Z; }
		double Length() const { return std::sqrt(Dot(*this)); }
	};

	FVec3 Lerp(const FVec3& A, const FVec3& B, double T);

	struct FProjectile
	{
		FVec3 Position;
		FVec3 Velocity;
		double TimeS = 0.0;
		double TravelledM = 0.0;
	};

	/** Exact step under constant gravity (no drag). GravityZ is negative (for example -9.81). */
	FProjectile StepProjectile(const FProjectile& In, double DeltaS, double GravityZ);

	/** Time for a round to cover a horizontal distance fired level, and how far it has dropped by then. */
	double TravelTimeS(double MuzzleVelocityMps, double DistanceM);
	double DropAtDistanceM(double MuzzleVelocityMps, double DistanceM, double GravityZ);

	struct FPenetration
	{
		bool bPassesThrough = false;
		double RemainingMm = 0.0;
		/** Multiplier for damage after this obstacle (remaining / initial penetration). */
		double DamageScale = 0.0;
	};

	/**
	 * A round passes an obstacle only when its remaining penetration is strictly greater than the material's
	 * steel-equivalent thickness: a 9 mm pistol round (3 mm) stops in a car engine block (60 mm) or a steel shutter (3 mm).
	 */
	FPenetration Penetrate(double RemainingMm, double InitialMm, double MaterialMm);

	/**
	 * Ray against an upright capsule (axis along Z). Returns the first parameter T in [0, 1] along A->B or a negative
	 * value when the segment misses. Used for lag-compensated hits against rewound character positions.
	 */
	double SegmentCapsuleHit(const FVec3& A, const FVec3& B, const FVec3& CapsuleCenter, double HalfHeight, double Radius);

	struct FBodyHit
	{
		EBodyRegion Region = EBodyRegion::Torso;
		/** True when the hit is on the character's left side (arms and legs). */
		bool bLeft = false;
	};

	/**
	 * Classifies a hit on a standing character from where it lands on the capsule: HeightFraction 0 at the feet to 1
	 * at the top of the head, LateralFraction -1 (left edge) to +1 (right edge) across the character's right vector.
	 */
	FBodyHit ClassifyBodyHit(double HeightFraction, double LateralFraction);

	// ---------------------------------------------------------------- Hit validation

	/** Server time window kept for lag compensation; rewinds never go further back (Technical design: 250 ms). */
	constexpr double MaxRewindS = 0.25;

	/** Time to rewind targets to for a shot the client says it fired at ClientShotTime. */
	double ClampRewindTime(double ServerNow, double ClientShotTime, double MaxRewind = MaxRewindS);

	struct FTimedPosition
	{
		double TimeS = 0.0;
		FVec3 Position;
		double YawDeg = 0.0;
	};

	/** Fixed ring of recent positions for one character (about 2 s at 30 Hz). */
	class FPositionHistory
	{
	public:
		static constexpr int Capacity = 64;

		void Record(double TimeS, const FVec3& Position, double YawDeg);
		/** Interpolated position at TimeS. False when the history is empty. Clamps to the oldest/newest sample. */
		bool Sample(double TimeS, FTimedPosition& Out) const;
		int Num() const { return Count; }
		void Reset() { Count = 0; Head = 0; }

	private:
		std::array<FTimedPosition, Capacity> Samples{};
		int Head = 0;
		int Count = 0;

		const FTimedPosition& At(int IndexFromOldest) const;
	};

	/**
	 * Fire-rate check as a token bucket: tokens refill at rpm/60 per second up to BurstCapacity, each shot costs one.
	 * A capacity of 2 absorbs network jitter that bunches two shots together; sustained fire above the weapon's rate
	 * is rejected.
	 */
	struct FFireRateValidator
	{
		double Tokens = 0.0;
		double LastTimeS = 0.0;
		bool bStarted = false;
	};
	bool TryConsumeShot(FFireRateValidator& Validator, double Rpm, double NowS, double BurstCapacity = 2.0);

	struct FRecoilKick
	{
		double PitchDeg = 0.0;
		double YawDeg = 0.0;
	};

	/**
	 * Deterministic recoil pattern: the climb grows 5% per consecutive shot (up to +50%) and the sideways kick is a
	 * seeded value in [-1, 1] times the weapon's horizontal recoil. Client and server compute the same pattern.
	 */
	FRecoilKick RecoilKickForShot(const FFirearmStats& Stats, int ShotIndex, std::uint32_t Seed);

	/** Accumulated recoil the server allows for when checking a shot's direction. */
	struct FRecoilState
	{
		double PitchDeg = 0.0;
		double YawDeg = 0.0;
		double LastShotS = -1.0;
		int ShotIndex = 0;
	};

	/** Recovers recoil for the time since the last shot, then adds this shot's kick. */
	void ApplyShotRecoil(FRecoilState& State, const FFirearmStats& Stats, double NowS, std::uint32_t Seed);

	/** Recoil left after recovering for DeltaS seconds. */
	void RecoverRecoil(FRecoilState& State, const FFirearmStats& Stats, double DeltaS);

	/**
	 * Largest angle (degrees) a shot may deviate from the server's view of the aim: spread for hip/ADS, plus the
	 * recoil currently accumulated, plus a latency tolerance.
	 */
	double AllowedAimDeviationDeg(const FFirearmStats& Stats, bool bAiming, const FRecoilState& Recoil, double ToleranceDeg);

	/** Angle in degrees between two non-zero vectors. */
	double AngleBetweenDeg(const FVec3& A, const FVec3& B);

	enum class EShotVerdict : int
	{
		Accepted,
		NoAmmo,
		FireRate,
		OutOfRange,
		NoLineOfSight,
		AimDeviation,
		MuzzleTooFar,
		SafeZone,
		Reloading
	};

	const char* ShotVerdictName(EShotVerdict Verdict);

	/** Whether a hit at DistanceM is inside the weapon's maximum range. */
	bool IsWithinRange(const FFirearmStats& Stats, double DistanceM);

	/** Melee reach check with a tolerance for movement between client and server. */
	bool IsMeleeInReach(double RangeCm, double DistanceCm, double ToleranceCm);

	// ---------------------------------------------------------------- Licences

	struct FCarryFacts
	{
		bool bCivilianLicensable = false;
		bool bPoliceIssue = false;
		int MinPoliceRank = 0;
		bool bHasWeaponLicence = false;
		bool bIsPolice = false;
		bool bOnDuty = false;
		int PoliceRank = 0;
	};

	enum class ECarryVerdict : int
	{
		Allowed,
		/** A licensable gun carried without a licence: the unlicensed_weapon crime when found. */
		Unlicensed,
		/** Not licensable to civilians at all (the SMG): also unlicensed_weapon when found. */
		Prohibited,
		/** Police-issue weapon held by someone who is not an on-duty officer of the required rank. */
		PoliceOnly
	};

	ECarryVerdict EvaluateCarry(const FCarryFacts& Facts);

	/** True when the verdict is a crime once police find the weapon. */
	inline bool IsCarryCrime(ECarryVerdict Verdict) { return Verdict == ECarryVerdict::Unlicensed || Verdict == ECarryVerdict::Prohibited || Verdict == ECarryVerdict::PoliceOnly; }

	// ---------------------------------------------------------------- Touch assists

	struct FAimAssistInput
	{
		/** Angles from the current aim to the target (degrees, signed). */
		double YawErrorDeg = 0.0;
		double PitchErrorDeg = 0.0;
		double DistanceM = 0.0;
		/** Player setting 0..1. */
		double Strength = 0.5;
		double ConeDeg = 8.0;
		double MaxDistanceM = 60.0;
		/** Degrees per second at full strength. */
		double PullDegPerS = 30.0;
		double DeltaS = 0.0;
	};

	/** Aim correction for one frame; zero outside the cone or range. Never overshoots the target. */
	FRecoilKick AimAssistPull(const FAimAssistInput& Input);
}
