// Copyright [Working title]. All rights reserved.

#include "BharatTest.h"
#include "Rules/VehicleRules.h"

using namespace bharat::rules;

namespace
{
	struct FRowSpec
	{
		const char* Id;
		double PowerKw;
		double TorqueNm;
		double MaxRpm;
		double TopSpeed;
		int Gears;
		EGearboxKind Kind;
		EVehicleClass Class;
		double WheelRadius;
	};

	// The ten rows of data/tables/vehicles.json with the max_rpm and wheel radius of traffic.json vehicle_physics.
	const FRowSpec Rows[] = {
		{"bike_commuter_100", 5.9, 8.0, 8500, 90, 4, EGearboxKind::Manual, EVehicleClass::TwoWheeler, 0.30},
		{"scooter_110", 5.8, 8.7, 7500, 85, 1, EGearboxKind::Cvt, EVehicleClass::TwoWheeler, 0.25},
		{"cruiser_350", 14.9, 27.0, 6100, 115, 5, EGearboxKind::Manual, EVehicleClass::TwoWheeler, 0.33},
		{"sports_200", 18.5, 18.5, 10500, 135, 6, EGearboxKind::Manual, EVehicleClass::TwoWheeler, 0.31},
		{"auto_cng", 7.0, 19.0, 5000, 60, 4, EGearboxKind::Manual, EVehicleClass::ThreeWheeler, 0.22},
		{"car_hatch", 50.0, 90.0, 6200, 150, 5, EGearboxKind::Manual, EVehicleClass::Car, 0.28},
		{"car_sedan", 75.0, 140.0, 6300, 175, 6, EGearboxKind::Automatic, EVehicleClass::Car, 0.31},
		{"car_suv", 100.0, 300.0, 4200, 165, 6, EGearboxKind::Manual, EVehicleClass::Car, 0.36},
		{"police_jeep", 90.0, 280.0, 4200, 140, 5, EGearboxKind::Manual, EVehicleClass::Service, 0.36},
		{"ambulance", 75.0, 220.0, 4000, 120, 5, EGearboxKind::Manual, EVehicleClass::Service, 0.35},
	};
}

BHARAT_TEST(VehicleRules, TorqueCurveMakesRatedPowerForEveryRow)
{
	for (const FRowSpec& Row : Rows)
	{
		const std::vector<FTorquePoint> Curve = BuildTorqueCurve(Row.PowerKw, Row.TorqueNm, Row.MaxRpm, 900.0);
		BHARAT_CHECK(Curve.size() >= 4);
		const double Peak = PeakPowerKw(Curve, Row.TorqueNm);
		BHARAT_CHECK_NEAR(Peak, Row.PowerKw, Row.PowerKw * 0.08);
		for (std::size_t Index = 1; Index < Curve.size(); ++Index)
		{
			BHARAT_CHECK(Curve[Index].Rpm > Curve[Index - 1].Rpm);
			BHARAT_CHECK(Curve[Index].Normalised <= 1.0);
		}
	}
}

BHARAT_TEST(VehicleRules, GearsReachTopSpeedNearTheLimiter)
{
	for (const FRowSpec& Row : Rows)
	{
		const FGearSetup Gears = BuildGears(Row.Gears, Row.TopSpeed, Row.WheelRadius, Row.MaxRpm, Row.Kind, Row.Class);
		BHARAT_CHECK(!Gears.ForwardRatios.empty());
		const double Top = SpeedAtRpmKmh(Row.MaxRpm, Gears.ForwardRatios.back(), Gears.FinalDrive, Row.WheelRadius);
		BHARAT_CHECK_NEAR(Top, Row.TopSpeed / 0.95, 1.0);
		for (std::size_t Index = 1; Index < Gears.ForwardRatios.size(); ++Index)
		{
			BHARAT_CHECK(Gears.ForwardRatios[Index] < Gears.ForwardRatios[Index - 1]);
		}
		BHARAT_CHECK(Gears.ShiftUpRpm > Gears.ShiftDownRpm);
	}
	// A CVT runs as six virtual steps even though the row says one gear.
	BHARAT_CHECK_EQ(BuildGears(1, 85, 0.25, 7500, EGearboxKind::Cvt, EVehicleClass::TwoWheeler).ForwardRatios.size(), 6u);
	BHARAT_CHECK_EQ(BuildGears(4, 90, 0.3, 8500, EGearboxKind::Manual, EVehicleClass::TwoWheeler).ForwardRatios.size(), 4u);
}

BHARAT_TEST(VehicleRules, DragPowerIsPlausible)
{
	// A small hatchback needs roughly 10-15 kW to hold 100 km/h.
	const double Power = PowerToHoldSpeedKw(100.0, 880.0, 0.33, 2.0, 0.012);
	BHARAT_CHECK(Power > 8.0 && Power < 18.0);
}

BHARAT_TEST(VehicleRules, FuelMatchesRatedEconomyAtReference)
{
	FFuelModel Bike;
	Bike.EconomyKmPerUnit = 65.0;
	Bike.MassKg = 112.0;
	// 10 km at the reference load with one rider, at 40 km/h (900 s): exactly 10 / 65 litres.
	BHARAT_CHECK_NEAR(FuelUsed(Bike, 10.0, Bike.ReferenceLoad, Bike.ReferencePayloadKg, 900.0), 10.0 / 65.0, 1e-9);
	// Hard acceleration burns more; a pillion burns more.
	BHARAT_CHECK(FuelUsed(Bike, 10.0, 0.9, 75.0, 900.0) > FuelUsed(Bike, 10.0, 0.35, 75.0, 900.0));
	BHARAT_CHECK(FuelUsed(Bike, 10.0, 0.35, 150.0, 900.0) > FuelUsed(Bike, 10.0, 0.35, 75.0, 900.0));
	// Idling in a jam for an hour burns the idle rate.
	FFuelModel Car;
	Car.EconomyKmPerUnit = 20.0;
	Car.MassKg = 880.0;
	Car.IdleUnitsPerHour = 0.8;
	BHARAT_CHECK_NEAR(FuelUsed(Car, 0.0, 0.05, 75.0, 3600.0), 0.8, 1e-9);
	BHARAT_CHECK(FuelUsed(Car, -1.0, 0.0, 0.0, -5.0) >= 0.0);
	// Range at reference matches the tank times the economy.
	BHARAT_CHECK_NEAR(RangeKm(Bike, 10.0, 75.0), 650.0, 1.0);
}

BHARAT_TEST(VehicleRules, ReserveAndRefuel)
{
	BHARAT_CHECK(IsReserve(1.4, 5.3, EVehicleClass::TwoWheeler)); // the HUD mockup: "1.4 L fuel · reserve"
	BHARAT_CHECK(!IsReserve(3.0, 5.3, EVehicleClass::TwoWheeler));
	BHARAT_CHECK(IsReserve(4.0, 35.0, EVehicleClass::Car));
	BHARAT_CHECK(!IsReserve(10.0, 35.0, EVehicleClass::Car));
	BHARAT_CHECK_EQ(RefuelUnits(20.0, 1.4, 5.3), 3);
	BHARAT_CHECK_EQ(RefuelUnits(2.0, 1.4, 35.0), 2);
	BHARAT_CHECK_EQ(RefuelUnits(5.0, 34.5, 35.0), 0);
	BHARAT_CHECK_EQ(RefuelUnits(-3.0, 0.0, 35.0), 0);
}

BHARAT_TEST(VehicleRules, GripBySurfaceWearAndWater)
{
	const FSurfaceGrip Tar{0.85, 0.55};
	BHARAT_CHECK_NEAR(TyreGrip(Tar, 0.0, 0.0, 0.0, 50.0), 0.85, 1e-9);
	BHARAT_CHECK_NEAR(TyreGrip(Tar, 1.0, 0.0, 0.0, 50.0), 0.55, 1e-9);
	BHARAT_CHECK(TyreGrip(Tar, 1.0, 1.0, 0.0, 50.0) < TyreGrip(Tar, 0.0, 1.0, 0.0, 50.0));
	BHARAT_CHECK(TyreGrip(Tar, 0.0, 1.0, 0.0, 50.0) < 0.85);
	// Standing water only matters at speed.
	BHARAT_CHECK_NEAR(TyreGrip(Tar, 1.0, 0.0, 0.03, 40.0), 0.55, 1e-9);
	BHARAT_CHECK(TyreGrip(Tar, 1.0, 0.0, 0.03, 100.0) < 0.4);
	BHARAT_CHECK(TyreGrip({0.1, 0.05}, 1.0, 1.0, 0.1, 150.0) >= 0.05);
}

BHARAT_TEST(VehicleRules, BrakingDistances)
{
	// 50 km/h on dry tar with ABS: about 13 m of braking.
	BHARAT_CHECK_NEAR(BrakingDistanceM(50.0, 0.8, true, 0.0), 12.94, 0.05);
	// Locked wheels (no ABS) stop longer; wet stops longer still.
	BHARAT_CHECK(BrakingDistanceM(50.0, 0.8, false, 0.0) > BrakingDistanceM(50.0, 0.8, true, 0.0));
	BHARAT_CHECK(BrakingDistanceM(50.0, 0.5, true, 0.0) > BrakingDistanceM(50.0, 0.8, true, 0.0));
	// Reaction distance: 1 s at 36 km/h is 10 m.
	BHARAT_CHECK_NEAR(BrakingDistanceM(36.0, 0.8, true, 1.0) - BrakingDistanceM(36.0, 0.8, true, 0.0), 10.0, 1e-9);
	// Doubling speed quadruples the braking part.
	BHARAT_CHECK_NEAR(BrakingDistanceM(100.0, 0.8, true, 0.0) / BrakingDistanceM(50.0, 0.8, true, 0.0), 4.0, 1e-9);
}

BHARAT_TEST(VehicleRules, OverloadedAutoTipsInSharpTurns)
{
	FTipOverInput Normal;
	Normal.Occupants = 4;
	FTipOverInput Overloaded = Normal;
	Overloaded.Occupants = 7;
	BHARAT_CHECK_NEAR(TipOverThresholdG(Normal), 0.55, 1e-9);
	BHARAT_CHECK(TipOverThresholdG(Overloaded) < 0.4);
	// 30 km/h round a 15 m corner is about 0.47 g.
	const double G = LateralG(30.0, 15.0);
	BHARAT_CHECK_NEAR(G, 0.472, 0.005);
	BHARAT_CHECK(!ShouldTipOver(G, TipOverThresholdG(Normal), 1.0));
	BHARAT_CHECK(ShouldTipOver(G, TipOverThresholdG(Overloaded), 1.0));
	// A kerb jolt shorter than the hold time does not tip.
	BHARAT_CHECK(!ShouldTipOver(G, TipOverThresholdG(Overloaded), 0.1));
	FTipOverInput Cargo = Normal;
	Cargo.CargoKg = 300.0;
	BHARAT_CHECK(TipOverThresholdG(Cargo) < TipOverThresholdG(Normal));
}

BHARAT_TEST(VehicleRules, TwoWheelerLeanAndCounterSteer)
{
	BHARAT_CHECK_NEAR(EquilibriumLeanDeg(GravityMs2), 45.0, 1e-9);
	BHARAT_CHECK_NEAR(EquilibriumLeanDeg(0.0), 0.0, 1e-9);
	// Starting a right lean (positive) the rider first pushes the bar left (negative).
	BHARAT_CHECK(CounterSteerDeg(20.0, 0.0, 40.0, 0.1) < 0.0);
	BHARAT_CHECK(CounterSteerDeg(-20.0, 0.0, 40.0, 0.1) > 0.0);
	// Once leaned in, the bar follows the turn.
	BHARAT_CHECK(CounterSteerDeg(20.0, 20.0, 40.0, 2.0) > 0.0);
	BHARAT_CHECK_NEAR(MaxLeanDeg(1.0), 45.0, 1e-9);
	BHARAT_CHECK_NEAR(PillionBalancePenalty(106.0, 70.0, 0.0), 0.0, 1e-9);
	BHARAT_CHECK(PillionBalancePenalty(106.0, 70.0, 70.0) > PillionBalancePenalty(195.0, 70.0, 70.0));
}

BHARAT_TEST(VehicleRules, OverheatingInJams)
{
	FEngineHeatParams Params;
	Params.AmbientC = 34.0;
	// Healthy car cruising: settles at the thermostat.
	double Temperature = 34.0;
	for (int Step = 0; Step < 3600; ++Step)
	{
		Temperature = EngineTemperatureStep(Temperature, 1.0, 0.3, 40.0, 1.0, Params);
	}
	BHARAT_CHECK_NEAR(Temperature, Params.ThermostatC, 1.0);
	// Healthy car idling in a jam: still fine (the fan works).
	double Jam = 90.0;
	for (int Step = 0; Step < 3600; ++Step)
	{
		Jam = EngineTemperatureStep(Jam, 1.0, 0.1, 0.0, 1.0, Params);
	}
	BHARAT_CHECK(Jam < Params.OverheatC);
	// A damaged radiator boils over in the same jam.
	double Damaged = 90.0;
	for (int Step = 0; Step < 3600; ++Step)
	{
		Damaged = EngineTemperatureStep(Damaged, 1.0, 0.1, 0.0, 0.2, Params);
	}
	BHARAT_CHECK(Damaged >= Params.OverheatC);
	BHARAT_CHECK_NEAR(EnginePowerFactor(1.0, 90.0, Params), 1.0, 1e-9);
	BHARAT_CHECK(EnginePowerFactor(1.0, Params.OverheatC - 2.0, Params) < 0.7);
	BHARAT_CHECK_NEAR(EnginePowerFactor(1.0, Params.OverheatC, Params), 0.0, 1e-9);
	BHARAT_CHECK_NEAR(EnginePowerFactor(0.5, 90.0, Params), 0.65, 1e-9);
}

BHARAT_TEST(VehicleRules, BreakdownProbabilities)
{
	const FBreakdownRates Rates;
	BHARAT_CHECK_NEAR(ServiceWear(1500.0, 3000.0), 0.5, 1e-9);
	BHARAT_CHECK_NEAR(WearHazardMultiplier(0.8), 1.0, 1e-9);
	BHARAT_CHECK(WearHazardMultiplier(2.0) > 10.0);
	BHARAT_CHECK(PunctureProbability(Rates, 10.0, 0.0, 4.0) > PunctureProbability(Rates, 10.0, 0.0, 1.0));
	BHARAT_CHECK(PunctureProbability(Rates, 10.0, 1.0, 1.0) > PunctureProbability(Rates, 10.0, 0.0, 1.0));
	BHARAT_CHECK_NEAR(PunctureProbability(Rates, 0.0, 1.0, 4.0), 0.0, 1e-12);
	BHARAT_CHECK(PunctureProbability(Rates, 1e7, 1.0, 4.0) <= 1.0);
	BHARAT_CHECK(BatteryFailureProbability(Rates, 0.1, 0.5) > 50.0 * BatteryFailureProbability(Rates, 1.0, 0.5));
	BHARAT_CHECK(EngineFailureProbability(Rates, 100.0, 2.0, 1.0) > EngineFailureProbability(Rates, 100.0, 0.5, 1.0));
	BHARAT_CHECK(EngineFailureProbability(Rates, 100.0, 0.5, 0.2) > EngineFailureProbability(Rates, 100.0, 0.5, 1.0));
	BHARAT_CHECK_NEAR(ImpactHealthLoss(4.0, 1.0, 60.0), 0.0, 1e-12);
	BHARAT_CHECK(ImpactHealthLoss(60.0, 1.0, 60.0) > ImpactHealthLoss(30.0, 1.0, 60.0));
	BHARAT_CHECK(ImpactHealthLoss(500.0, 1.0, 60.0) <= 1.0);
}

BHARAT_TEST(VehicleRules, PedestrianStrikeGrowsWithSpeed)
{
	auto Total = [](const std::vector<FInjuryHit>& Hits)
	{
		double Sum = 0.0;
		for (const FInjuryHit& Hit : Hits)
		{
			Sum += Hit.Damage;
			BHARAT_CHECK(Hit.FractureChance >= 0.0 && Hit.FractureChance <= 1.0 && Hit.BleedChance >= 0.0 && Hit.BleedChance <= 1.0);
		}
		return Sum;
	};
	BHARAT_CHECK(PedestrianStrikeInjuries(5.0, true).empty());
	BHARAT_CHECK_EQ(PedestrianStrikeInjuries(15.0, true).size(), 1u);
	BHARAT_CHECK(PedestrianStrikeInjuries(15.0, true).front().Part == EBodyPart::LeftLeg);
	BHARAT_CHECK(PedestrianStrikeInjuries(15.0, false).front().Part == EBodyPart::RightLeg);
	BHARAT_CHECK_EQ(PedestrianStrikeInjuries(50.0, true).size(), 3u);
	// The city's 50 limit is usually survivable only with care; 20 in the bazaar is not deadly.
	BHARAT_CHECK(Total(PedestrianStrikeInjuries(20.0, true)) < 30.0);
	BHARAT_CHECK(Total(PedestrianStrikeInjuries(70.0, true)) > 100.0);
	BHARAT_CHECK(Total(PedestrianStrikeInjuries(500.0, true)) <= 260.0);
}

BHARAT_TEST(VehicleRules, FasterClosingVehicleIsAtFault)
{
	BHARAT_CHECK(IsOtherAtFault(0.0, 40.0));
	BHARAT_CHECK(!IsOtherAtFault(40.0, 0.0));
	BHARAT_CHECK(!IsOtherAtFault(30.0, 30.0));
}

BHARAT_TEST(VehicleRules, AssistsChangeHelpNotPhysics)
{
	BHARAT_CHECK_NEAR(AssistStrength(0), 0.0, 1e-12);
	BHARAT_CHECK_NEAR(AssistStrength(3), 1.0, 1e-12);
	// Off: exactly what was asked.
	BHARAT_CHECK_NEAR(TractionControlThrottle(1.0, 0.5, 0.0), 1.0, 1e-12);
	BHARAT_CHECK(TractionControlThrottle(1.0, 0.5, 1.0) < 0.1);
	BHARAT_CHECK_NEAR(TractionControlThrottle(0.7, 0.05, 1.0), 0.7, 1e-12);
	BHARAT_CHECK_NEAR(SteeringHelp(1.0, 100.0, 0.0, 0.0), 1.0, 1e-12);
	BHARAT_CHECK(SteeringHelp(1.0, 100.0, 0.0, 1.0) < 0.6);
	BHARAT_CHECK(SteeringHelp(0.0, 60.0, 0.6, 1.0) < 0.0);
	BHARAT_CHECK_NEAR(BrakeHelp(1.0, 0.5, false, 0.0), 1.0, 1e-12);
	BHARAT_CHECK(BrakeHelp(1.0, 0.5, false, 1.0) < 1.0);
	BHARAT_CHECK_NEAR(BrakeHelp(1.0, 0.5, true, 1.0), 1.0, 1e-12);
}

BHARAT_TEST(VehicleRules, LicenceClassesAndLearnerRules)
{
	BHARAT_CHECK(LicenceCovers(ELicenceClass::Mcwg, ELicenceClass::Mcwog));
	BHARAT_CHECK(!LicenceCovers(ELicenceClass::Mcwog, ELicenceClass::Mcwg));
	BHARAT_CHECK(!LicenceCovers(ELicenceClass::Lmv, ELicenceClass::Auto));

	FLicenceHolding None;
	BHARAT_CHECK(CheckLicence(None, ELicenceClass::Lmv, false, 0) == ELicenceCheck::NoLicence);
	FLicenceHolding Car;
	Car.Full = {ELicenceClass::Lmv};
	BHARAT_CHECK(CheckLicence(Car, ELicenceClass::Lmv, false, 3) == ELicenceCheck::Ok);
	BHARAT_CHECK(CheckLicence(Car, ELicenceClass::Mcwg, false, 0) == ELicenceCheck::WrongClass);
	FLicenceHolding Learner;
	Learner.Learner = {ELicenceClass::Mcwog};
	BHARAT_CHECK(CheckLicence(Learner, ELicenceClass::Mcwog, true, 0) == ELicenceCheck::Ok);
	BHARAT_CHECK(CheckLicence(Learner, ELicenceClass::Mcwog, true, 1) == ELicenceCheck::LearnerWithPillion);
	BHARAT_CHECK(CheckLicence(Learner, ELicenceClass::Mcwog, false, 0) == ELicenceCheck::LearnerWithoutLPlate);
	FLicenceHolding Suspended = Car;
	Suspended.bSuspended = true;
	BHARAT_CHECK(CheckLicence(Suspended, ELicenceClass::Lmv, false, 0) == ELicenceCheck::Suspended);
}
