// Copyright [Working title]. All rights reserved.
//
// Turns table rows into a Chaos vehicle. FBharatVehicleSetup is plain data, so automation tests check all ten rows
// without a physics scene; ApplyTo writes it into the movement component.

#pragma once

#include "ChaosVehicleWheel.h"
#include "CoreMinimal.h"
#include "Vehicles/BharatVehicleTypes.h"

#include "BharatVehicleSetup.generated.h"

class UChaosWheeledVehicleMovementComponent;

/** Steered, not driven by default. Radius, brakes and grip are set per vehicle from the tables. */
UCLASS()
class BHARAT_API UBharatWheelFront : public UChaosVehicleWheel
{
	GENERATED_BODY()

public:
	UBharatWheelFront();
};

UCLASS()
class BHARAT_API UBharatWheelRear : public UChaosVehicleWheel
{
	GENERATED_BODY()

public:
	UBharatWheelRear();
};

struct BHARAT_API FBharatWheelSpec
{
	/** Bone (or socket) of the skeletal mesh the wheel follows. */
	FName Bone;
	bool bFront = false;
	bool bDriven = false;
	float BrakeTorqueNm = 0.f;
	float HandbrakeTorqueNm = 0.f;
	float MaxSteerDeg = 0.f;
};

struct BHARAT_API FBharatVehicleSetup
{
	EBharatVehicleClass Class = EBharatVehicleClass::Car;
	float MassKg = 1000.f;
	float WheelRadiusCm = 30.f;
	float MaxTorqueNm = 90.f;
	float MaxRpm = 6000.f;
	float IdleRpm = 900.f;
	float CogHeightCm = 50.f;
	float DragCoefficient = 0.35f;
	float ChassisWidthCm = 170.f;
	float ChassisHeightCm = 140.f;
	bool bAbs = false;
	bool bFrontDrive = false;
	bool bRearDrive = true;
	/** Normalised torque by engine speed. */
	std::vector<bharat::rules::FTorquePoint> TorqueCurve;
	bharat::rules::FGearSetup Gears;
	bharat::rules::EGearboxKind Gearbox = bharat::rules::EGearboxKind::Manual;
	TArray<FBharatWheelSpec> Wheels;

	static FBharatVehicleSetup Build(const FBharatVehicleRow& Row, const FBharatVehiclePhysicsRow& Physics);

	/** Empty when the setup can drive, otherwise what is wrong (bad data). */
	FString Validate() const;

	/** Writes the setup. Call before the vehicle's physics state exists, or recreate it afterwards. */
	void ApplyTo(UChaosWheeledVehicleMovementComponent& Movement, bool bAutomaticGears) const;

	/** Per-wheel values that exist only after the wheels were created. */
	void ApplyToWheels(UChaosWheeledVehicleMovementComponent& Movement) const;
};
