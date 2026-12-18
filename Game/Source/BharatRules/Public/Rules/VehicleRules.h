// Copyright [Working title]. All rights reserved.
//
// Vehicle rules (docs/01_Game_design.md, "Driving, traffic law, vehicles and combat"; realism table "Driving").
// Pure functions with no Unreal types: Vehicles/ calls them from the Chaos vehicle pawn and its components, and
// Tests/VehicleRulesTest.cpp checks them natively. Every tunable number arrives as a parameter from data/tables.

#pragma once

#include "Rules/RulesCommon.h"

#include <array>
#include <vector>

namespace bharat::rules
{
	inline constexpr double GravityMs2 = 9.80665;

	enum class EVehicleClass : int
	{
		TwoWheeler,
		ThreeWheeler,
		Car,
		Service
	};

	enum class EFuelKind : int
	{
		Petrol,
		Diesel,
		Cng
	};

	enum class EGearboxKind : int
	{
		Manual,
		Automatic,
		Cvt
	};

	// ---------------------------------------------------------------------------------------------------------
	// Engine and gearbox setup from the Vehicles table
	// ---------------------------------------------------------------------------------------------------------

	struct FTorquePoint
	{
		double Rpm = 0.0;
		/** Torque as a fraction of peak torque, 0..1. */
		double Normalised = 0.0;
	};

	/**
	 * Builds a torque curve whose peak torque is TorqueNm and whose peak power is PowerKw at no more than MaxRpm.
	 * Small engines peak late (narrow curve), big diesels peak early (flat curve): the shape follows from how far
	 * the rated power is above what peak torque alone could make at the peak-torque rpm.
	 */
	std::vector<FTorquePoint> BuildTorqueCurve(double PowerKw, double TorqueNm, double MaxRpm, double IdleRpm);

	/** Peak power (kW) a torque curve produces, sampled every 50 rpm. Used to check BuildTorqueCurve. */
	double PeakPowerKw(const std::vector<FTorquePoint>& Curve, double TorqueNm);

	struct FGearSetup
	{
		/** Forward ratios, first gear first. A CVT has one ratio and the transmission varies it continuously. */
		std::vector<double> ForwardRatios;
		double ReverseRatio = 0.0;
		double FinalDrive = 1.0;
		double ShiftUpRpm = 0.0;
		double ShiftDownRpm = 0.0;
	};

	/**
	 * Chooses a final drive so the top gear reaches TopSpeedKmh just under MaxRpm, and spaces the lower gears
	 * geometrically, the way real commuter gearboxes are laid out (first gear about 3x top gear for bikes, 3.5x for cars).
	 */
	FGearSetup BuildGears(int Gears, double TopSpeedKmh, double WheelRadiusM, double MaxRpm, EGearboxKind Kind, EVehicleClass Class);

	/** Road speed (km/h) at a given rpm in a given gear. */
	double SpeedAtRpmKmh(double Rpm, double GearRatio, double FinalDrive, double WheelRadiusM);

	/** Aerodynamic drag coefficient check: power needed (kW) to hold a speed against drag and rolling resistance. */
	double PowerToHoldSpeedKw(double SpeedKmh, double MassKg, double DragCoefficient, double FrontalAreaM2, double RollingResistance);

	// ---------------------------------------------------------------------------------------------------------
	// Fuel (litres; CNG in kg)
	// ---------------------------------------------------------------------------------------------------------

	struct FFuelModel
	{
		/** Rated economy from vehicles.json: km per litre (or per kg of CNG). */
		double EconomyKmPerUnit = 20.0;
		/** Kerb mass of the vehicle. */
		double MassKg = 1000.0;
		/** Engine load at which the rated economy is measured (steady city cruising). */
		double ReferenceLoad = 0.35;
		/** Payload included in the rated figure (one rider or driver). */
		double ReferencePayloadKg = 75.0;
		/** Litres (or kg) per hour burned at idle, from traffic.json vehicle_physics. */
		double IdleUnitsPerHour = 0.5;
		/** How strongly each extra kilogram of payload (relative to kerb mass) raises consumption. */
		double PayloadSensitivity = 0.6;
	};

	/**
	 * Fuel burned over one step. Distance-based use scales with engine load (0..1, throttle times rpm share) and
	 * with payload relative to kerb mass; idling burns IdleUnitsPerHour on top. Never negative.
	 */
	double FuelUsed(const FFuelModel& Model, double DistanceKm, double EngineLoad, double PayloadKg, double Seconds);

	/** Kilometres the remaining fuel covers at the rated economy and the given payload, for the HUD "reserve" hint. */
	double RangeKm(const FFuelModel& Model, double FuelUnits, double PayloadKg);

	/** True when the tank is in reserve (the HUD shows "reserve"); bikes have a 1.5 L reserve (30% of a small scooter tank), cars about 12%. */
	bool IsReserve(double FuelUnits, double TankUnits, EVehicleClass Class);

	/**
	 * Litres (or kg) a pump sells for a request: never more than the free space, whole units only (prices.json is
	 * per unit and the ledger rounds once per purchase, D-007). Returns 0 when less than one unit fits.
	 */
	int RefuelUnits(double RequestedUnits, double CurrentUnits, double TankUnits);

	// ---------------------------------------------------------------------------------------------------------
	// Grip and braking
	// ---------------------------------------------------------------------------------------------------------

	struct FSurfaceGrip
	{
		double DryMu = 0.85;
		double WetMu = 0.55;
	};

	/**
	 * Tyre-road friction coefficient. Wetness 0..1 blends dry to wet; tyre wear 0..1 costs up to 25% of grip and
	 * twice that in the wet (bald tyres cannot clear water); standing water above 5 mm adds aquaplaning loss that
	 * grows with speed above 60 km/h.
	 */
	double TyreGrip(const FSurfaceGrip& Surface, double Wetness, double TyreWear, double WaterDepthM, double SpeedKmh);

	/** Friction a locked (sliding) tyre keeps; without ABS a panic stop locks the wheels. */
	double LockedWheelMu(double PeakMu);

	/**
	 * Stopping distance in metres from SpeedKmh, including the driver's reaction distance. ABS brakes near the peak
	 * friction; without ABS the wheels lock (unless the brake help assist pulses them), so the sliding friction applies.
	 */
	double BrakingDistanceM(double SpeedKmh, double PeakMu, bool bHasAbs, double ReactionSeconds);

	/** Deceleration (m/s^2) the brakes can deliver at this friction. */
	double MaxDecelerationMs2(double PeakMu, bool bHasAbs);

	// ---------------------------------------------------------------------------------------------------------
	// Stability: auto-rickshaw tip-over and two-wheeler lean
	// ---------------------------------------------------------------------------------------------------------

	struct FTipOverInput
	{
		/** tip_over_lateral_g from vehicles.json at the rated load (driver plus seats-1 passengers). */
		double BaseThresholdG = 0.55;
		int Seats = 4;
		int Occupants = 1;
		double KerbMassKg = 375.0;
		double PersonMassKg = 70.0;
		/** Cargo in kg (vendor stock, luggage). */
		double CargoKg = 0.0;
	};

	/**
	 * Lateral acceleration (in g) at which the vehicle starts to lift its inside wheel. Every occupant above the seat
	 * count sits higher and further out (the classic overloaded auto), costing 12% of the threshold each; heavy cargo
	 * raises the centre of gravity too. The threshold never rises above the rated value.
	 */
	double TipOverThresholdG(const FTipOverInput& Input);

	/** Lateral acceleration in g for a speed and turn radius. */
	double LateralG(double SpeedKmh, double TurnRadiusM);

	/** True once the lateral load has stayed above the threshold for at least HoldSeconds (a kerb bump is not enough). */
	bool ShouldTipOver(double LateralGValue, double ThresholdG, double SecondsAboveThreshold, double HoldSeconds = 0.25);

	/** Equilibrium lean angle (degrees) for a two-wheeler cornering at this lateral acceleration. */
	double EquilibriumLeanDeg(double LateralAccelMs2);

	/**
	 * Steering angle (degrees, signed like the target lean) a rider applies in the first instant of a turn: a brief
	 * push the "wrong" way that starts the lean, then the bar follows the lean. Phase 0..1 is time since the turn began
	 * over the counter-steer duration.
	 */
	double CounterSteerDeg(double TargetLeanDeg, double CurrentLeanDeg, double SpeedKmh, double Phase);

	/** Maximum lean (degrees) before the tyres let go, from grip: atan(mu). */
	double MaxLeanDeg(double Mu);

	/**
	 * Balance penalty 0..1 a pillion adds (0 when alone). A heavier pillion relative to the bike makes it harder to
	 * hold the lean at walking pace, which is why scooters wobble two-up at signals.
	 */
	double PillionBalancePenalty(double BikeMassKg, double RiderKg, double PillionKg);

	// ---------------------------------------------------------------------------------------------------------
	// Damage, heat and breakdowns
	// ---------------------------------------------------------------------------------------------------------

	struct FEngineHeatParams
	{
		double AmbientC = 30.0;
		/** Normal running temperature the thermostat holds when the radiator works. */
		double ThermostatC = 90.0;
		/** Temperature at which the engine cuts out (overheated breakdown). */
		double OverheatC = 118.0;
		/** Heat added per second at full load, in degrees C. */
		double HeatPerSecondFullLoad = 1.6;
		/** Cooling per second per degree above ambient with full airflow and a healthy radiator. */
		double CoolingPerDegree = 0.035;
		/** Air-cooled two-wheelers lack a fan: they depend on road speed for airflow. */
		bool bAirCooled = false;
	};

	/**
	 * Engine temperature after one step. Heat comes from load (idling still makes heat); cooling comes from airflow
	 * (road speed, plus a radiator fan when liquid-cooled) scaled by radiator health. A jam on a hot afternoon with a
	 * damaged radiator boils over; normal driving settles at the thermostat.
	 */
	double EngineTemperatureStep(double TemperatureC, double Seconds, double EngineLoad, double SpeedKmh, double RadiatorHealth, const FEngineHeatParams& Params);

	/** Power multiplier 0..1 from engine health (0..1) and temperature (limp mode close to overheating). */
	double EnginePowerFactor(double EngineHealth, double TemperatureC, const FEngineHeatParams& Params);

	struct FBreakdownRates
	{
		/** Punctures per 1,000 km on good tar with new tyres. */
		double PuncturesPer1000Km = 0.8;
		/** Chance per engine start that a healthy, serviced battery fails. */
		double BatteryFailPerStart = 0.0005;
		/** Engine failures per 1,000 km when serviced on time. */
		double EngineFailuresPer1000Km = 0.02;
	};

	/** Service wear: 0 just after a service, 1 at the service interval, above 1 when overdue. */
	double ServiceWear(double KmSinceService, double ServiceIntervalKm);

	/** Multiplier on breakdown hazards from service wear: 1 while within the interval, rising steeply when overdue. */
	double WearHazardMultiplier(double Wear);

	/** Probability of at least one puncture over DistanceKm. SurfaceRisk is 1 on tar, about 4 on potholed or debris roads. */
	double PunctureProbability(const FBreakdownRates& Rates, double DistanceKm, double TyreWear, double SurfaceRisk);

	/** Probability that the battery fails on this engine start. BatteryHealth 0..1 (it ages with wear). */
	double BatteryFailureProbability(const FBreakdownRates& Rates, double BatteryHealth, double Wear);

	/** Probability of an engine failure over DistanceKm from wear and engine health. */
	double EngineFailureProbability(const FBreakdownRates& Rates, double DistanceKm, double Wear, double EngineHealth);

	/** Health loss 0..1 a component takes from an impact with this change in speed (km/h) and share of the blow. */
	double ImpactHealthLoss(double DeltaVKmh, double Share, double Robustness);

	// ---------------------------------------------------------------------------------------------------------
	// Crash injuries (handed to ABharatCharacter::ApplyBodyDamage by the vehicle)
	// ---------------------------------------------------------------------------------------------------------

	enum class EBodyPart : int
	{
		Head,
		Torso,
		LeftArm,
		RightArm,
		LeftLeg,
		RightLeg
	};

	struct FInjuryHit
	{
		EBodyPart Part = EBodyPart::Torso;
		double Damage = 0.0;
		double BleedChance = 0.0;
		double FractureChance = 0.0;
	};

	/**
	 * A person on foot struck by a vehicle. The bumper breaks the legs, then the body goes onto the bonnet and the
	 * head follows. Below 8 km/h it is only a push. People inside vehicles use bharat::rules::injury (ResolveCrash).
	 */
	std::vector<FInjuryHit> PedestrianStrikeInjuries(double SpeedKmh, bool bFromLeft);

	/**
	 * Which side caused a collision between two vehicles: true when the other vehicle was closing faster than this
	 * one, so its driver answers for the damage. Speeds are the components towards each other (km/h).
	 */
	bool IsOtherAtFault(double OwnClosingKmh, double OtherClosingKmh);

	// ---------------------------------------------------------------------------------------------------------
	// Driving assists: they change how much help the rider gets, never the physics (docs/01, "Assists")
	// ---------------------------------------------------------------------------------------------------------

	/** Assist strength from the setting: Off 0, Low 0.33, Medium 0.66, Full 1. */
	double AssistStrength(int Level);

	/**
	 * Traction control: throttle actually sent to the engine when the driven wheels slip. SlipRatio is wheel speed
	 * over road speed minus 1. With Off the rider gets exactly what they asked for.
	 */
	double TractionControlThrottle(double RequestedThrottle, double SlipRatio, double Strength);

	/**
	 * Steering help: limits steering at speed (so a full thumb swipe at 80 km/h does not spin the car) and adds
	 * counter-steer when the rear slides (YawRateError > 0 means oversteer to the left, in rad/s).
	 */
	double SteeringHelp(double RequestedSteer, double SpeedKmh, double YawRateError, double Strength);

	/**
	 * Brake help: on a vehicle without ABS a panic stop locks the wheels. The assist pulses the brake to keep slip
	 * under the threshold, the way a careful rider cadence-brakes; it never brakes harder than the rider asked.
	 */
	double BrakeHelp(double RequestedBrake, double WheelSlip, bool bHasAbs, double Strength);

	// ---------------------------------------------------------------------------------------------------------
	// Licences (DECISIONS.md D-022)
	// ---------------------------------------------------------------------------------------------------------

	enum class ELicenceClass : int
	{
		None,
		Mcwog,
		Mcwg,
		Auto,
		Lmv
	};

	enum class ELicenceCheck : int
	{
		Ok,
		NoLicence,
		WrongClass,
		Suspended,
		LearnerWithPillion,
		LearnerWithoutLPlate
	};

	struct FLicenceHolding
	{
		std::vector<ELicenceClass> Full;
		std::vector<ELicenceClass> Learner;
		bool bSuspended = false;
	};

	/** True if a licence of class Held lets you drive a vehicle needing Required (a geared-bike licence covers scooters). */
	bool LicenceCovers(ELicenceClass Held, ELicenceClass Required);

	/**
	 * Whether this holder may drive this vehicle right now. A learner may ride with an L-plate and without a pillion
	 * (or, in a car or auto, without passengers other than a licensed instructor, which the game does not model, so
	 * any passenger counts).
	 */
	ELicenceCheck CheckLicence(const FLicenceHolding& Holding, ELicenceClass Required, bool bLPlateFitted, int Passengers);
}
