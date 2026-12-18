// Copyright [Working title]. All rights reserved.
//
// Injuries per body part, crash injuries, bleeding, collapse and the hospital bill (docs/01_Game_design.md,
// "Injuries", "Death"; DECISIONS.md D-027). Engine-free: UBharatInjuryComponent calls these on the dedicated server.
// Every random roll goes through FInjuryRandom with a seed so outcomes are reproducible in tests and in replays.
// Tunable numbers come from data/tables/injuries.json; the defaults below mirror that file.

#pragma once

#include "Rules/RulesCommon.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace bharat::rules::injury
{
	enum class EBodyPart : int
	{
		Head,
		Torso,
		LeftArm,
		RightArm,
		LeftLeg,
		RightLeg,
		Count
	};

	constexpr int BodyPartCount = static_cast<int>(EBodyPart::Count);

	inline bool IsArm(EBodyPart Part) { return Part == EBodyPart::LeftArm || Part == EBodyPart::RightArm; }
	inline bool IsLeg(EBodyPart Part) { return Part == EBodyPart::LeftLeg || Part == EBodyPart::RightLeg; }
	inline bool IsLimb(EBodyPart Part) { return IsArm(Part) || IsLeg(Part); }

	/** Mirrors EBharatDamageKind in Core/BharatTypes.h (same order). */
	enum class EDamageKind : int
	{
		Bullet,
		Pellet,
		Melee,
		Crash,
		Fall,
		Bleeding,
		Environment
	};

	enum class EBleedSeverity : int
	{
		None,
		Minor,
		Severe
	};

	/** Small, fast, seeded generator (SplitMix64). Same seed, same injuries. */
	class FInjuryRandom
	{
	public:
		explicit FInjuryRandom(std::uint64_t Seed) : State(Seed) {}

		std::uint64_t NextU64();
		/** Uniform in [0, 1). */
		double NextUnit();
		/** True with probability Chance (clamped to 0..1). */
		bool Roll(double Chance);
		/** Uniform integer in [0, Count). Count must be > 0. */
		int NextIndex(int Count);

	private:
		std::uint64_t State;
	};

	/** Numbers from injuries.json (rows "bleeding_minor", "bleeding_severe" and the settings array). */
	struct FInjuryTuning
	{
		/** Health per second lost by one minor / severe bleeding wound until it is bandaged. */
		double MinorBleedHealthPerSecond = 0.1;
		double SevereBleedHealthPerSecond = 0.4;
		/** A bleeding hit at or above this damage bleeds severely. */
		double SevereBleedDamage = 25.0;
		/** A head hit at or above this damage causes a head injury (blurred vision). */
		double HeadInjuryDamage = 15.0;
		/** Blood volume percent lost per health point lost to bleeding. */
		double BloodLossPerHealth = 1.0;
		/** Collapse when health falls to this value or below ("critical health"). */
		double DownedHealth = 0.0;
		/** Collapse when blood volume falls to this percent or below. */
		double CollapseBloodVolume = 40.0;
		/** Blood volume below which the hospital must operate. */
		double SurgeryBloodVolume = 55.0;
		/** Armour turns a stopped round into blunt trauma: fracture chance is multiplied by this. */
		double ArmourFractureMultiplier = 0.0;
	};

	/** One validated hit (from FBharatDamageEvent). Damage is already after multipliers and armour. */
	struct FHitInput
	{
		EBodyPart Part = EBodyPart::Torso;
		EDamageKind Kind = EDamageKind::Bullet;
		double Damage = 0.0;
		double BleedChance = 0.0;
		double FractureChance = 0.0;
		bool bStoppedByArmour = false;
	};

	struct FHitOutcome
	{
		EBodyPart Part = EBodyPart::Torso;
		double HealthLoss = 0.0;
		EBleedSeverity Bleed = EBleedSeverity::None;
		bool bFracture = false;
		bool bHeadInjury = false;
	};

	/** Rolls bleeding and fractures for one hit. Fractures happen only on arms and legs; armour stops bleeding. */
	FHitOutcome ResolveHit(const FHitInput& Hit, const FInjuryTuning& Tuning, FInjuryRandom& Random);

	/** Open: two-wheelers, autos and pedestrians (helmet matters). Enclosed: cars (seatbelt matters). */
	enum class ECrashExposure : int
	{
		Open,
		Enclosed
	};

	/** One row of injuries.json crash_bands: what a crash at MinSpeedKmh or faster does. */
	struct FCrashBand
	{
		ECrashExposure Exposure = ECrashExposure::Open;
		double MinSpeedKmh = 0.0;
		double HeadDamage = 0.0;
		double TorsoDamage = 0.0;
		double LimbDamage = 0.0;
		int LimbHits = 1;
		double BleedChance = 0.0;
		double FractureChance = 0.0;
		double HeadInjuryChance = 0.0;
		/** Applied to open crashes when a helmet is worn. */
		double HelmetHeadDamageMultiplier = 1.0;
		double HelmetHeadInjuryMultiplier = 1.0;
		/** Applied to enclosed crashes when the seatbelt is fastened. */
		double SeatbeltDamageMultiplier = 1.0;
		double SeatbeltHeadInjuryMultiplier = 1.0;
	};

	/** The crash matrix as written in injuries.json. */
	std::vector<FCrashBand> MakeDefaultCrashBands();

	struct FCrashInput
	{
		double SpeedKmh = 0.0;
		ECrashExposure Exposure = ECrashExposure::Open;
		bool bHelmet = false;
		bool bSeatbelt = false;
	};

	/** The fastest band of the exposure whose MinSpeedKmh <= speed, or nullptr below every band (no injury). */
	const FCrashBand* SelectCrashBand(const std::vector<FCrashBand>& Bands, ECrashExposure Exposure, double SpeedKmh);

	/** Injuries of one crash: head, torso and LimbHits random limbs. Empty below the lowest band. */
	std::vector<FHitOutcome> ResolveCrash(const FCrashInput& Crash, const std::vector<FCrashBand>& Bands, const FInjuryTuning& Tuning, FInjuryRandom& Random);

	struct FBleedTick
	{
		double HealthLoss = 0.0;
		double BloodLoss = 0.0;
	};

	/** Health and blood lost over DeltaSeconds from the open wounds. There is no regeneration (Game design). */
	FBleedTick TickBleeding(int MinorWounds, int SevereWounds, double DeltaSeconds, const FInjuryTuning& Tuning);

	/** Collapse at critical health or critical blood loss. */
	bool ShouldCollapse(double Health, double BloodVolume, const FInjuryTuning& Tuning);

	/** Hits of DamagePerHit needed to bring Health down to the collapse threshold (0 if DamagePerHit <= 0). */
	int HitsToDown(double Health, double DamagePerHit, const FInjuryTuning& Tuning);

	/** What the hospital treats. Counts are of injuries still open on arrival (bandaged wounds are closed). */
	struct FTreatmentNeeds
	{
		bool bCollapsed = false;
		int OpenWounds = 0;
		int Fractures = 0;
		bool bHeadInjury = false;
		bool bSevereTorsoOrHeadBleed = false;
		double BloodVolume = 100.0;
		bool bAmbulance = false;
	};

	/** Price list item ids for each treatment (injuries.json treatment_item values and settings). */
	struct FTreatmentItems
	{
		std::string Emergency = "hosp_emergency";
		std::string Wound = "hosp_bleeding";
		std::string Fracture = "hosp_fracture";
		std::string HeadInjury = "hosp_head_injury";
		std::string Surgery = "hosp_surgery";
		std::string Ambulance = "svc_ambulance";
	};

	struct FBillLine
	{
		std::string ItemId;
		int Quantity = 0;
	};

	/** Surgery for a severe bleed to the torso or head, or for blood volume below the surgery threshold. */
	bool NeedsSurgery(const FTreatmentNeeds& Needs, const FInjuryTuning& Tuning);

	/**
	 * Composes the hospital bill as price-list lines; Nakama prices them through srv_charge (CONTRACTS section 4).
	 * Order: ambulance, emergency, surgery, wounds, fractures, head injury. Lines with quantity 0 are left out.
	 */
	std::vector<FBillLine> ComposeHospitalBill(const FTreatmentNeeds& Needs, const FTreatmentItems& Items, const FInjuryTuning& Tuning);

	/** Total of a bill given a price lookup (for the estimate shown before treatment). Unknown items count 0. */
	template <typename TPriceLookup>
	Rupees EstimateBill(const std::vector<FBillLine>& Lines, TPriceLookup&& PriceOf)
	{
		Rupees Total = 0;
		for (const FBillLine& Line : Lines)
		{
			Total += static_cast<Rupees>(PriceOf(Line.ItemId)) * Line.Quantity;
		}
		return Total;
	}
}
