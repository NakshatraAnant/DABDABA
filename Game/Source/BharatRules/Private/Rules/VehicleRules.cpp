// Copyright [Working title]. All rights reserved.

#include "Rules/VehicleRules.h"

#include <algorithm>

namespace bharat::rules
{
	namespace
	{
		constexpr double Pi = 3.14159265358979323846;
		constexpr double AirDensity = 1.2;

		double Lerp(double A, double B, double Alpha)
		{
			return A + (B - A) * Alpha;
		}

		double Clamp01(double Value)
		{
			return Clamp(Value, 0.0, 1.0);
		}

		double PowerKwAt(double TorqueNm, double Rpm)
		{
			return TorqueNm * 2.0 * Pi * Rpm / 60.0 / 1000.0;
		}

		double EvalCurve(const std::vector<FTorquePoint>& Curve, double Rpm)
		{
			if (Curve.empty())
			{
				return 0.0;
			}
			if (Rpm <= Curve.front().Rpm)
			{
				return Curve.front().Normalised;
			}
			for (std::size_t Index = 1; Index < Curve.size(); ++Index)
			{
				if (Rpm <= Curve[Index].Rpm)
				{
					const FTorquePoint& A = Curve[Index - 1];
					const FTorquePoint& B = Curve[Index];
					const double Span = B.Rpm - A.Rpm;
					return Span > 0.0 ? Lerp(A.Normalised, B.Normalised, (Rpm - A.Rpm) / Span) : B.Normalised;
				}
			}
			return Curve.back().Normalised;
		}
	}

	std::vector<FTorquePoint> BuildTorqueCurve(double PowerKw, double TorqueNm, double MaxRpm, double IdleRpm)
	{
		const double SafeTorque = std::max(TorqueNm, 1.0);
		const double SafeIdle = std::max(IdleRpm, 500.0);
		double LimitRpm = std::max(MaxRpm, SafeIdle + 1500.0);

		// Rpm of peak power is about 85% of the rev limit on every road engine.
		double PowerRpm = 0.85 * LimitRpm;
		double PowerShare = PowerKw * 1000.0 * 60.0 / (2.0 * Pi * PowerRpm * SafeTorque);
		if (PowerShare > 1.0)
		{
			// The rated torque cannot make the rated power below the limit: the engine must rev higher.
			PowerShare = 1.0;
			PowerRpm = PowerKw * 1000.0 * 60.0 / (2.0 * Pi * SafeTorque);
			LimitRpm = std::max(LimitRpm, PowerRpm / 0.85);
		}
		PowerShare = std::max(PowerShare, 0.5);

		// Peak torque rpm: early enough that power still rises up to PowerRpm (d(T*rpm)/drpm >= 0 there).
		const double LatestTorqueRpm = PowerRpm * (2.0 * PowerShare - 1.0) / PowerShare;
		double TorqueRpm = std::min(0.55 * PowerRpm, LatestTorqueRpm);
		TorqueRpm = std::max(TorqueRpm, SafeIdle + 250.0);
		if (TorqueRpm >= PowerRpm)
		{
			TorqueRpm = 0.5 * (SafeIdle + PowerRpm);
		}

		std::vector<FTorquePoint> Curve;
		Curve.push_back({0.0, 0.45});
		Curve.push_back({SafeIdle, 0.6});
		Curve.push_back({TorqueRpm, 1.0});
		Curve.push_back({PowerRpm, PowerShare});
		Curve.push_back({LimitRpm, PowerShare * 0.85});
		return Curve;
	}

	double PeakPowerKw(const std::vector<FTorquePoint>& Curve, double TorqueNm)
	{
		if (Curve.empty())
		{
			return 0.0;
		}
		double Best = 0.0;
		for (double Rpm = 0.0; Rpm <= Curve.back().Rpm; Rpm += 50.0)
		{
			Best = std::max(Best, PowerKwAt(TorqueNm * EvalCurve(Curve, Rpm), Rpm));
		}
		return Best;
	}

	FGearSetup BuildGears(int Gears, double TopSpeedKmh, double WheelRadiusM, double MaxRpm, EGearboxKind Kind, EVehicleClass Class)
	{
		FGearSetup Setup;
		// A CVT has no fixed steps; the transmission runs it as six close virtual steps so the engine stays near
		// peak power the way a scooter's variator does.
		const int Steps = Kind == EGearboxKind::Cvt ? 6 : std::max(Gears, 1);
		const double Radius = std::max(WheelRadiusM, 0.1);
		const double WheelRpmAtTop = (std::max(TopSpeedKmh, 10.0) / 3.6) / (2.0 * Pi * Radius) * 60.0;
		const double OverallTop = 0.95 * MaxRpm / WheelRpmAtTop;

		const bool bCarLike = Class == EVehicleClass::Car || Class == EVehicleClass::Service;
		const double TopRatio = (bCarLike && Steps >= 5) ? 0.8 : 1.0;
		double Spread = 3.0;
		if (bCarLike)
		{
			Spread = Steps >= 6 ? 4.6 : 3.8;
		}
		else if (Class == EVehicleClass::ThreeWheeler)
		{
			Spread = 3.6;
		}
		else if (Kind == EGearboxKind::Cvt)
		{
			Spread = 2.6;
		}

		Setup.FinalDrive = OverallTop / TopRatio;
		const double First = TopRatio * Spread;
		for (int Gear = 0; Gear < Steps; ++Gear)
		{
			const double Alpha = Steps > 1 ? static_cast<double>(Gear) / static_cast<double>(Steps - 1) : 1.0;
			Setup.ForwardRatios.push_back(First * std::pow(TopRatio / First, Alpha));
		}
		if (Steps == 1)
		{
			Setup.ForwardRatios.front() = TopRatio;
		}
		Setup.ReverseRatio = First * 1.1;
		Setup.ShiftUpRpm = 0.9 * MaxRpm;
		Setup.ShiftDownRpm = 0.5 * MaxRpm;
		return Setup;
	}

	double SpeedAtRpmKmh(double Rpm, double GearRatio, double FinalDrive, double WheelRadiusM)
	{
		const double Overall = GearRatio * FinalDrive;
		if (Overall <= 0.0)
		{
			return 0.0;
		}
		return Rpm / Overall / 60.0 * 2.0 * Pi * WheelRadiusM * 3.6;
	}

	double PowerToHoldSpeedKw(double SpeedKmh, double MassKg, double DragCoefficient, double FrontalAreaM2, double RollingResistance)
	{
		const double V = SpeedKmh / 3.6;
		const double Drag = 0.5 * AirDensity * DragCoefficient * FrontalAreaM2 * V * V * V;
		const double Rolling = RollingResistance * MassKg * GravityMs2 * V;
		return (Drag + Rolling) / 1000.0;
	}

	double FuelUsed(const FFuelModel& Model, double DistanceKm, double EngineLoad, double PayloadKg, double Seconds)
	{
		const double Distance = std::max(DistanceKm, 0.0);
		const double Time = std::max(Seconds, 0.0);
		const double Economy = std::max(Model.EconomyKmPerUnit, 0.1);
		const double RefLoad = std::max(Model.ReferenceLoad, 0.05);
		const double LoadFactor = 0.55 + 0.45 * Clamp01(EngineLoad) / RefLoad;
		const double PayloadFactor = std::max(0.8, 1.0 + Model.PayloadSensitivity * (PayloadKg - Model.ReferencePayloadKg) / std::max(Model.MassKg, 50.0));
		const double Moving = Distance / Economy * LoadFactor * PayloadFactor;

		// Idling burns fuel by the hour; once the vehicle moves at more than walking pace that burn is part of the
		// rated economy already.
		const double SpeedKmh = Time > 0.0 ? Distance / (Time / 3600.0) : 0.0;
		const double IdleShare = Clamp01(1.0 - SpeedKmh / 15.0);
		const double Idle = std::max(Model.IdleUnitsPerHour, 0.0) * Time / 3600.0 * IdleShare;
		return Moving + Idle;
	}

	double RangeKm(const FFuelModel& Model, double FuelUnits, double PayloadKg)
	{
		const double PerKm = FuelUsed(Model, 1.0, Model.ReferenceLoad, PayloadKg, 90.0);
		return PerKm > 0.0 ? std::max(FuelUnits, 0.0) / PerKm : 0.0;
	}

	bool IsReserve(double FuelUnits, double TankUnits, EVehicleClass Class)
	{
		if (Class == EVehicleClass::TwoWheeler)
		{
			return FuelUnits <= std::min(1.5, 0.3 * TankUnits);
		}
		return FuelUnits <= 0.12 * TankUnits;
	}

	int RefuelUnits(double RequestedUnits, double CurrentUnits, double TankUnits)
	{
		const double Free = std::max(TankUnits - std::max(CurrentUnits, 0.0), 0.0);
		const double Wanted = std::min(std::max(RequestedUnits, 0.0), Free);
		return static_cast<int>(std::floor(Wanted + 1e-9));
	}

	double TyreGrip(const FSurfaceGrip& Surface, double Wetness, double TyreWear, double WaterDepthM, double SpeedKmh)
	{
		const double Wet = Clamp01(Wetness);
		double Mu = Lerp(Surface.DryMu, Surface.WetMu, Wet);
		const double WearLoss = std::min(0.5, 0.25 * Clamp01(TyreWear) * (1.0 + Wet));
		Mu *= 1.0 - WearLoss;
		if (WaterDepthM > 0.005 && SpeedKmh > 60.0)
		{
			const double Aquaplane = std::min(0.7, (SpeedKmh - 60.0) / 60.0 * std::min(1.0, WaterDepthM / 0.02) * 0.7 * (1.0 + Clamp01(TyreWear)));
			Mu *= 1.0 - std::min(Aquaplane, 0.7);
		}
		return std::max(Mu, 0.05);
	}

	double LockedWheelMu(double PeakMu)
	{
		return 0.75 * PeakMu;
	}

	double MaxDecelerationMs2(double PeakMu, bool bHasAbs)
	{
		const double Effective = bHasAbs ? 0.95 * PeakMu : LockedWheelMu(PeakMu);
		return std::max(Effective, 0.01) * GravityMs2;
	}

	double BrakingDistanceM(double SpeedKmh, double PeakMu, bool bHasAbs, double ReactionSeconds)
	{
		const double V = std::max(SpeedKmh, 0.0) / 3.6;
		return V * V / (2.0 * MaxDecelerationMs2(PeakMu, bHasAbs)) + V * std::max(ReactionSeconds, 0.0);
	}

	double TipOverThresholdG(const FTipOverInput& Input)
	{
		const int Excess = std::max(Input.Occupants - Input.Seats, 0);
		double Threshold = Input.BaseThresholdG * (1.0 - 0.12 * static_cast<double>(Excess));
		const double RatedPayload = static_cast<double>(std::max(Input.Seats, 1)) * Input.PersonMassKg;
		const double CargoShare = std::max(Input.CargoKg, 0.0) / std::max(Input.KerbMassKg + RatedPayload, 1.0);
		Threshold *= 1.0 - std::min(0.3, 0.5 * CargoShare);
		return Clamp(Threshold, 0.15, Input.BaseThresholdG);
	}

	double LateralG(double SpeedKmh, double TurnRadiusM)
	{
		if (TurnRadiusM <= 0.0)
		{
			return 0.0;
		}
		const double V = SpeedKmh / 3.6;
		return V * V / TurnRadiusM / GravityMs2;
	}

	bool ShouldTipOver(double LateralGValue, double ThresholdG, double SecondsAboveThreshold, double HoldSeconds)
	{
		return std::fabs(LateralGValue) > ThresholdG && SecondsAboveThreshold >= HoldSeconds;
	}

	double EquilibriumLeanDeg(double LateralAccelMs2)
	{
		return std::atan(LateralAccelMs2 / GravityMs2) * 180.0 / Pi;
	}

	double CounterSteerDeg(double TargetLeanDeg, double CurrentLeanDeg, double SpeedKmh, double Phase)
	{
		const double Error = TargetLeanDeg - CurrentLeanDeg;
		if (std::fabs(Error) < 0.5)
		{
			return TargetLeanDeg * 0.15 * 30.0 / std::max(SpeedKmh, 10.0);
		}
		const double Push = Clamp(6.0 - SpeedKmh / 20.0, 1.5, 6.0);
		const double Direction = Error > 0.0 ? 1.0 : -1.0;
		if (Phase < 1.0)
		{
			// Push the bar away from the turn: the contact patch steers out and the bike falls into the lean.
			return -Direction * Push * (1.0 - Clamp01(Phase));
		}
		return TargetLeanDeg * 0.15 * 30.0 / std::max(SpeedKmh, 10.0);
	}

	double MaxLeanDeg(double Mu)
	{
		return std::atan(std::max(Mu, 0.0)) * 180.0 / Pi;
	}

	double PillionBalancePenalty(double BikeMassKg, double RiderKg, double PillionKg)
	{
		if (PillionKg <= 0.0)
		{
			return 0.0;
		}
		return Clamp01(1.2 * PillionKg / std::max(BikeMassKg + RiderKg, 1.0));
	}

	double EngineTemperatureStep(double TemperatureC, double Seconds, double EngineLoad, double SpeedKmh, double RadiatorHealth, const FEngineHeatParams& Params)
	{
		const double Dt = std::max(Seconds, 0.0);
		const double Heat = Params.HeatPerSecondFullLoad * (0.15 + 0.85 * Clamp01(EngineLoad)) * Dt;
		double Airflow = Clamp01(SpeedKmh / 40.0);
		// Liquid-cooled engines have a fan; air-cooled singles only get convection when standing still.
		Airflow = std::max(Airflow, Params.bAirCooled ? 0.25 : 0.6);
		const double Health = Clamp01(RadiatorHealth);
		const double Above = std::max(TemperatureC - Params.AmbientC, 0.0);
		// Below the thermostat the coolant bypasses the radiator, so the engine warms up quickly to running temperature.
		const double ThermostatShare = TemperatureC >= Params.ThermostatC ? 1.0 : 0.1;
		const double Cooling = Params.CoolingPerDegree * Above * Airflow * Health * ThermostatShare * Dt;
		double Next = TemperatureC + Heat - Cooling;
		// A healthy cooling system holds the thermostat: cooling at the thermostat beats the heat, so we settle there.
		if (TemperatureC >= Params.ThermostatC && Next < Params.ThermostatC && Heat > 0.0)
		{
			Next = Params.ThermostatC;
		}
		return std::max(Next, Params.AmbientC);
	}

	double EnginePowerFactor(double EngineHealth, double TemperatureC, const FEngineHeatParams& Params)
	{
		if (EngineHealth <= 0.0 || TemperatureC >= Params.OverheatC)
		{
			return 0.0;
		}
		double Factor = Clamp01(0.3 + 0.7 * EngineHealth);
		const double LimpStart = Params.OverheatC - 10.0;
		if (TemperatureC > LimpStart)
		{
			Factor *= Lerp(1.0, 0.5, (TemperatureC - LimpStart) / 10.0);
		}
		return Factor;
	}

	double ServiceWear(double KmSinceService, double ServiceIntervalKm)
	{
		return std::max(KmSinceService, 0.0) / std::max(ServiceIntervalKm, 1.0);
	}

	double WearHazardMultiplier(double Wear)
	{
		if (Wear <= 1.0)
		{
			return 1.0;
		}
		const double Over = Wear - 1.0;
		return 1.0 + 4.0 * Over + 8.0 * Over * Over;
	}

	double PunctureProbability(const FBreakdownRates& Rates, double DistanceKm, double TyreWear, double SurfaceRisk)
	{
		const double Wear = Clamp01(TyreWear);
		const double Expected = Rates.PuncturesPer1000Km * std::max(DistanceKm, 0.0) / 1000.0 * std::max(SurfaceRisk, 0.0) * (1.0 + 3.0 * Wear * Wear);
		return 1.0 - std::exp(-Expected);
	}

	double BatteryFailureProbability(const FBreakdownRates& Rates, double BatteryHealth, double Wear)
	{
		const double Weak = 1.0 - Clamp01(BatteryHealth);
		return Clamp01(Rates.BatteryFailPerStart * (1.0 + 400.0 * Weak * Weak * Weak) * WearHazardMultiplier(Wear));
	}

	double EngineFailureProbability(const FBreakdownRates& Rates, double DistanceKm, double Wear, double EngineHealth)
	{
		const double Expected = Rates.EngineFailuresPer1000Km * std::max(DistanceKm, 0.0) / 1000.0 * WearHazardMultiplier(Wear) * (1.0 + 5.0 * (1.0 - Clamp01(EngineHealth)));
		return 1.0 - std::exp(-Expected);
	}

	double ImpactHealthLoss(double DeltaVKmh, double Share, double Robustness)
	{
		const double Energy = std::max(DeltaVKmh - 5.0, 0.0) / std::max(Robustness, 1.0);
		return Clamp01(Clamp01(Share) * std::pow(Energy, 1.5));
	}

	std::vector<FInjuryHit> PedestrianStrikeInjuries(double SpeedKmh, bool bFromLeft)
	{
		std::vector<FInjuryHit> Hits;
		if (!(SpeedKmh >= 8.0))
		{
			return Hits;
		}
		const double Speed = std::min(SpeedKmh, 160.0);
		const double Severity = Speed - 8.0;
		const double Fracture = std::clamp((Speed - 15.0) / 50.0, 0.0, 0.95);
		const double Bleed = std::clamp((Speed - 12.0) / 60.0, 0.0, 0.8);
		Hits.push_back({bFromLeft ? EBodyPart::LeftLeg : EBodyPart::RightLeg, std::min(0.8 * Severity, 60.0), Bleed, Fracture});
		if (Speed >= 20.0)
		{
			Hits.push_back({EBodyPart::Torso, std::min(0.7 * (Speed - 15.0), 100.0), Bleed * 0.5, Fracture * 0.5});
		}
		if (Speed >= 30.0)
		{
			Hits.push_back({EBodyPart::Head, std::min(1.2 * (Speed - 25.0), 100.0), Bleed, Fracture * 0.4});
		}
		return Hits;
	}

	bool IsOtherAtFault(double OwnClosingKmh, double OtherClosingKmh)
	{
		return OtherClosingKmh > OwnClosingKmh;
	}

	double AssistStrength(int Level)
	{
		return Clamp(static_cast<double>(Level), 0.0, 3.0) / 3.0;
	}

	double TractionControlThrottle(double RequestedThrottle, double SlipRatio, double Strength)
	{
		const double Requested = Clamp01(RequestedThrottle);
		if (SlipRatio <= 0.1)
		{
			return Requested;
		}
		const double Cut = Clamp01((SlipRatio - 0.1) * 4.0) * Clamp01(Strength);
		return Requested * (1.0 - Cut);
	}

	double SteeringHelp(double RequestedSteer, double SpeedKmh, double YawRateError, double Strength)
	{
		const double S = Clamp01(Strength);
		const double Limit = 1.0 - S * Clamp((SpeedKmh - 30.0) / 90.0, 0.0, 0.6);
		double Steer = Clamp(RequestedSteer, -Limit, Limit);
		Steer -= Clamp(YawRateError * 0.5, -0.5, 0.5) * S;
		return Clamp(Steer, -1.0, 1.0);
	}

	double BrakeHelp(double RequestedBrake, double WheelSlip, bool bHasAbs, double Strength)
	{
		const double Requested = Clamp01(RequestedBrake);
		if (bHasAbs || Strength <= 0.0 || WheelSlip <= 0.2)
		{
			return Requested;
		}
		return Requested * (1.0 - 0.5 * Clamp01(Strength));
	}

	bool LicenceCovers(ELicenceClass Held, ELicenceClass Required)
	{
		if (Required == ELicenceClass::None)
		{
			return true;
		}
		return Held == Required || (Held == ELicenceClass::Mcwg && Required == ELicenceClass::Mcwog);
	}

	ELicenceCheck CheckLicence(const FLicenceHolding& Holding, ELicenceClass Required, bool bLPlateFitted, int Passengers)
	{
		if (Required == ELicenceClass::None)
		{
			return ELicenceCheck::Ok;
		}
		if (Holding.bSuspended)
		{
			return ELicenceCheck::Suspended;
		}
		for (ELicenceClass Held : Holding.Full)
		{
			if (LicenceCovers(Held, Required))
			{
				return ELicenceCheck::Ok;
			}
		}
		for (ELicenceClass Held : Holding.Learner)
		{
			if (LicenceCovers(Held, Required))
			{
				if (Passengers > 0)
				{
					return ELicenceCheck::LearnerWithPillion;
				}
				return bLPlateFitted ? ELicenceCheck::Ok : ELicenceCheck::LearnerWithoutLPlate;
			}
		}
		return (Holding.Full.empty() && Holding.Learner.empty()) ? ELicenceCheck::NoLicence : ELicenceCheck::WrongClass;
	}
}
