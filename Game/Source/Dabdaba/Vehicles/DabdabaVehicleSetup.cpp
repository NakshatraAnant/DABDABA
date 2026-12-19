// Copyright DABDABA. All rights reserved.

#include "Vehicles/DabdabaVehicleSetup.h"

#include "ChaosWheeledVehicleMovementComponent.h"

UDabdabaWheelFront::UDabdabaWheelFront()
{
	AxleType = EAxleType::Front;
	bAffectedBySteering = true;
	bAffectedByBrake = true;
	bAffectedByHandbrake = false;
	bAffectedByEngine = false;
	WheelWidth = 14.f;
	MaxSteerAngle = 38.f;
	SuspensionMaxRaise = 8.f;
	SuspensionMaxDrop = 10.f;
	SuspensionDampingRatio = 0.6f;
	SpringRate = 250.f;
}

UDabdabaWheelRear::UDabdabaWheelRear()
{
	AxleType = EAxleType::Rear;
	bAffectedBySteering = false;
	bAffectedByBrake = true;
	bAffectedByHandbrake = true;
	bAffectedByEngine = true;
	WheelWidth = 14.f;
	SuspensionMaxRaise = 8.f;
	SuspensionMaxDrop = 10.f;
	SuspensionDampingRatio = 0.6f;
	SpringRate = 250.f;
}

FDabdabaVehicleSetup FDabdabaVehicleSetup::Build(const FDabdabaVehicleRow& Row, const FDabdabaVehiclePhysicsRow& Physics)
{
	FDabdabaVehicleSetup Setup;
	Setup.Class = FDabdabaVehicleStatics::ClassFromId(Row.Class);
	Setup.MassKg = Row.MassKg;
	Setup.WheelRadiusCm = Physics.WheelRadiusM * 100.f;
	Setup.MaxTorqueNm = Row.TorqueNm;
	Setup.MaxRpm = Physics.MaxRpm;
	Setup.IdleRpm = Physics.IdleRpm;
	Setup.CogHeightCm = Physics.CogHeightM * 100.f;
	Setup.DragCoefficient = Physics.DragCoefficient;
	Setup.bAbs = Row.bAbs;
	Setup.Gearbox = FDabdabaVehicleStatics::GearboxFromId(Row.Gearbox);
	Setup.TorqueCurve = dabdaba::rules::BuildTorqueCurve(Row.PowerKw, Row.TorqueNm, Physics.MaxRpm, Physics.IdleRpm);
	Setup.Gears = dabdaba::rules::BuildGears(Row.Gears, Row.TopSpeedKmh, Physics.WheelRadiusM, Physics.MaxRpm, Setup.Gearbox, FDabdabaVehicleStatics::ToRules(Setup.Class));
	Setup.bFrontDrive = Physics.Drive != TEXT("rear");
	Setup.bRearDrive = Physics.Drive != TEXT("front");

	// The drag area of the table becomes a chassis box of the right size for Chaos (width x height = frontal area).
	float Width = 170.f;
	if (Setup.Class == EDabdabaVehicleClass::TwoWheeler)
	{
		Width = 60.f;
		Setup.Wheels = {{TEXT("Wheel_F"), true}, {TEXT("Wheel_R"), false}};
	}
	else if (Setup.Class == EDabdabaVehicleClass::ThreeWheeler)
	{
		Width = 130.f;
		Setup.Wheels = {{TEXT("Wheel_F"), true}, {TEXT("Wheel_RL"), false}, {TEXT("Wheel_RR"), false}};
	}
	else
	{
		Setup.Wheels = {{TEXT("Wheel_FL"), true}, {TEXT("Wheel_FR"), true}, {TEXT("Wheel_RL"), false}, {TEXT("Wheel_RR"), false}};
	}
	Setup.ChassisWidthCm = Width;
	Setup.ChassisHeightCm = Physics.FrontalAreaM2 * 10000.f / Width;

	// brake_torque_nm is the whole vehicle's; weight moves forward under braking, so the front takes 60%.
	int32 Front = 0;
	int32 Rear = 0;
	for (const FDabdabaWheelSpec& Wheel : Setup.Wheels)
	{
		(Wheel.bFront ? Front : Rear) += 1;
	}
	for (FDabdabaWheelSpec& Wheel : Setup.Wheels)
	{
		Wheel.bDriven = Wheel.bFront ? Setup.bFrontDrive : Setup.bRearDrive;
		Wheel.BrakeTorqueNm = Wheel.bFront ? Physics.BrakeTorqueNm * 0.6f / Front : Physics.BrakeTorqueNm * 0.4f / Rear;
		Wheel.HandbrakeTorqueNm = Wheel.bFront ? 0.f : Physics.HandbrakeTorqueNm / Rear;
		Wheel.MaxSteerDeg = Wheel.bFront ? Physics.MaxSteerDeg : 0.f;
	}
	return Setup;
}

FString FDabdabaVehicleSetup::Validate() const
{
	if (MassKg < 50.f || MassKg > 10000.f)
	{
		return FString::Printf(TEXT("mass %.0f kg"), MassKg);
	}
	if (TorqueCurve.size() < 3 || MaxTorqueNm <= 0.f || MaxRpm <= IdleRpm)
	{
		return TEXT("engine");
	}
	if (Gears.ForwardRatios.empty() || Gears.ReverseRatio <= 0.0 || Gears.FinalDrive <= 0.0 || Gears.ShiftUpRpm <= Gears.ShiftDownRpm)
	{
		return TEXT("gearbox");
	}
	for (size_t Index = 1; Index < Gears.ForwardRatios.size(); ++Index)
	{
		if (Gears.ForwardRatios[Index] >= Gears.ForwardRatios[Index - 1])
		{
			return TEXT("gear ratios must fall from first to top");
		}
	}
	if (!bFrontDrive && !bRearDrive)
	{
		return TEXT("no driven wheels");
	}
	if (WheelRadiusCm < 10.f || WheelRadiusCm > 80.f || Wheels.Num() < 2)
	{
		return TEXT("wheels");
	}
	return FString();
}

void FDabdabaVehicleSetup::ApplyTo(UChaosWheeledVehicleMovementComponent& Movement, bool bAutomaticGears) const
{
	Movement.Mass = MassKg;
	Movement.DragCoefficient = DragCoefficient;
	Movement.ChassisWidth = ChassisWidthCm;
	Movement.ChassisHeight = ChassisHeightCm;
	Movement.bEnableCenterOfMassOverride = true;
	Movement.CenterOfMassOverride = FVector(0.0, 0.0, CogHeightCm);
	Movement.bReverseAsBrake = true;

	Movement.EngineSetup.MaxTorque = MaxTorqueNm;
	Movement.EngineSetup.MaxRPM = MaxRpm;
	Movement.EngineSetup.EngineIdleRPM = IdleRpm;
	Movement.EngineSetup.EngineBrakeEffect = 0.05f;
	FRichCurve* Curve = Movement.EngineSetup.TorqueCurve.GetRichCurve();
	Curve->Reset();
	for (const dabdaba::rules::FTorquePoint& Point : TorqueCurve)
	{
		Curve->AddKey(static_cast<float>(Point.Rpm), static_cast<float>(Point.Normalised));
	}

	Movement.TransmissionSetup.bUseAutomaticGears = bAutomaticGears || Gearbox != dabdaba::rules::EGearboxKind::Manual;
	Movement.TransmissionSetup.bUseAutoReverse = true;
	Movement.TransmissionSetup.FinalRatio = static_cast<float>(Gears.FinalDrive);
	Movement.TransmissionSetup.ForwardGearRatios.Reset();
	for (double Ratio : Gears.ForwardRatios)
	{
		Movement.TransmissionSetup.ForwardGearRatios.Add(static_cast<float>(Ratio));
	}
	Movement.TransmissionSetup.ReverseGearRatios = {static_cast<float>(Gears.ReverseRatio)};
	Movement.TransmissionSetup.ChangeUpRPM = static_cast<float>(Gears.ShiftUpRpm);
	Movement.TransmissionSetup.ChangeDownRPM = static_cast<float>(Gears.ShiftDownRpm);
	// A CVT's virtual steps change without a pause; a clutch takes a moment.
	Movement.TransmissionSetup.GearChangeTime = Gearbox == dabdaba::rules::EGearboxKind::Cvt ? 0.05f : 0.3f;

	Movement.DifferentialSetup.DifferentialType = bFrontDrive && bRearDrive ? EVehicleDifferential::AllWheelDrive
		: bFrontDrive ? EVehicleDifferential::FrontWheelDrive : EVehicleDifferential::RearWheelDrive;
	Movement.DifferentialSetup.FrontRearSplit = 0.5f;
	Movement.SteeringSetup.SteeringType = Class == EDabdabaVehicleClass::Car || Class == EDabdabaVehicleClass::Service ? ESteeringType::Ackermann : ESteeringType::SingleAngle;

	Movement.WheelSetups.Reset();
	for (const FDabdabaWheelSpec& Wheel : Wheels)
	{
		FChaosWheelSetup WheelSetup;
		WheelSetup.WheelClass = Wheel.bFront ? UDabdabaWheelFront::StaticClass() : UDabdabaWheelRear::StaticClass();
		WheelSetup.BoneName = Wheel.Bone;
		Movement.WheelSetups.Add(WheelSetup);
	}
}

void FDabdabaVehicleSetup::ApplyToWheels(UChaosWheeledVehicleMovementComponent& Movement) const
{
	for (int32 Index = 0; Index < Wheels.Num() && Index < Movement.GetNumWheels(); ++Index)
	{
		const FDabdabaWheelSpec& Wheel = Wheels[Index];
		Movement.SetWheelRadius(Index, WheelRadiusCm);
		Movement.SetWheelMaxBrakeTorque(Index, Wheel.BrakeTorqueNm);
		Movement.SetWheelHandbrakeTorque(Index, Wheel.HandbrakeTorqueNm);
		Movement.SetAffectedByEngine(Index, Wheel.bDriven);
		Movement.SetABSEnabled(Index, bAbs);
		if (Wheel.bFront)
		{
			Movement.SetWheelMaxSteerAngle(Index, Wheel.MaxSteerDeg);
		}
	}
}
