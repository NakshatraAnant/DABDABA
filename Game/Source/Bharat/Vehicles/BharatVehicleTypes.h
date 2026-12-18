// Copyright [Working title]. All rights reserved.

#pragma once

#include "Core/BharatTypes.h"
#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "Rules/VehicleRtoRules.h"
#include "Rules/VehicleRules.h"

#include "BharatVehicleTypes.generated.h"

BHARAT_API DECLARE_LOG_CATEGORY_EXTERN(LogBharatVehicles, Log, All);

/** Table ids registered by Vehicles/ (BharatVehicleTypes.cpp). */
namespace BharatVehicleTables
{
	inline const FName Vehicles(TEXT("Vehicles"));
	inline const FName Physics(TEXT("VehiclePhysics"));
	inline const FName Surfaces(TEXT("VehicleSurfaces"));
	inline const FName Breakdowns(TEXT("VehicleBreakdowns"));
	inline const FName RtoQuiz(TEXT("RtoQuiz"));
	inline const FName RtoCourses(TEXT("RtoCourses"));
	inline const FName RtoQuestions(TEXT("RtoQuestions"));
}

/** vehicles.json vehicles. */
USTRUCT(BlueprintType)
struct BHARAT_API FBharatVehicleRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") FString Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") FText DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") FString Class;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") FString Licence;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") float MassKg = 1000.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") float PowerKw = 50.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") float TorqueNm = 90.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") float TopSpeedKmh = 120.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") FString Gearbox;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") int32 Gears = 5;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") bool bAbs = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") FString Fuel;
	/** Litres, or kilograms for CNG. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") float TankL = 40.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") float EconomyKmPerUnit = 18.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") int32 Seats = 4;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") bool bHelmetRequired = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") bool bSeatbelt = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") int64 PriceNew = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") int64 PriceUsed = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") FString InsuranceItem;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") FString PucItem;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") FString ServiceItem;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") float ServiceIntervalKm = 5000.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") bool bPlayerDrivable = true;
	/** Faction id ("police", "medics") when only that faction may drive it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") FString FactionOnly;
	/** Sideways g that starts to lift a wheel; 0 for vehicles that slide before they tip. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") float TipOverLateralG = 0.f;
};

/** traffic.json vehicle_physics (row name = vehicle id). */
USTRUCT(BlueprintType)
struct BHARAT_API FBharatVehiclePhysicsRow : public FTableRowBase
{
	GENERATED_BODY()


	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Data") FString Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") float WheelRadiusM = 0.3f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") float MaxRpm = 6000.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") float IdleRpm = 900.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") float CogHeightM = 0.5f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") float DragCoefficient = 0.35f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") float FrontalAreaM2 = 2.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") float RollingResistance = 0.013f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") float BrakeTorqueNm = 1500.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") float HandbrakeTorqueNm = 1500.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") float MaxSteerDeg = 38.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") float WadingDepthM = 0.3f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") float IdleFuelPerHour = 0.6f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") bool bAirCooled = false;
	/** "front", "rear" or "all". */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") FString Drive;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") float PanelRobustnessKmh = 60.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicle") float UprightStrength = 1.f;
};

/** traffic.json surfaces (row name = surface id; matches physical material names). */
USTRUCT(BlueprintType)
struct BHARAT_API FBharatSurfaceRow : public FTableRowBase
{
	GENERATED_BODY()


	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Data") FString Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Surface") float DryMu = 0.85f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Surface") float WetMu = 0.55f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Surface") float PunctureRisk = 1.f;
};

/** traffic.json breakdowns (row name = vehicle class id). */
USTRUCT(BlueprintType)
struct BHARAT_API FBharatBreakdownRow : public FTableRowBase
{
	GENERATED_BODY()


	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Data") FString Id;
	// The generated names follow the rule of Tools/DataBuild/flatten.mjs for "punctures_per_1000km".
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Breakdown") float PuncturesPer1000km = 0.8f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Breakdown") float BatteryFailPerStart = 0.0005f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Breakdown") float EngineFailuresPer1000km = 0.02f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Breakdown") float HeatPerSecondFullLoad = 1.6f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Breakdown") float CoolingPerDegree = 0.035f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Breakdown") float ThermostatC = 90.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Breakdown") float OverheatC = 118.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Breakdown") float TyreWearPer1000km = 0.05f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Breakdown") float BatteryWearPer1000km = 0.03f;
};

/** rto_questions.json quiz. */
USTRUCT(BlueprintType)
struct BHARAT_API FBharatRtoQuizRow : public FTableRowBase
{
	GENERATED_BODY()


	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Data") FString Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTO") int32 QuestionsPerTest = 15;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTO") int32 PassCorrect = 9;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTO") int32 TimeLimitS = 600;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTO") int32 RetryCooldownS = 600;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTO") FString FeeItem;
};

/** rto_questions.json courses. */
USTRUCT(BlueprintType)
struct BHARAT_API FBharatRtoCourseRow : public FTableRowBase
{
	GENERATED_BODY()


	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Data") FString Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTO") FString Licence;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTO") int32 MaxMinorFaults = 3;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTO") float TimeLimitS = 240.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTO") float SpeedLimitKmh = 25.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTO") bool bStallIsCritical = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTO") FString FeeItem;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTO") FString IssueItem;

	bharat::rules::FRtoCourseConfig ToConfig() const
	{
		bharat::rules::FRtoCourseConfig Config;
		Config.MaxMinorFaults = MaxMinorFaults;
		Config.TimeLimitSeconds = TimeLimitS;
		Config.SpeedLimitKmh = SpeedLimitKmh;
		Config.bStallIsCritical = bStallIsCritical;
		return Config;
	}
};

/** rto_questions.json questions. The table ships with the game, so the server marks the paper and trusts no score. */
USTRUCT(BlueprintType)
struct BHARAT_API FBharatRtoQuestionRow : public FTableRowBase
{
	GENERATED_BODY()


	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Data") FString Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTO") FString Category;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTO") FString TextEn;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTO") TArray<FString> OptionsEn;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTO") FString TextHi;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTO") TArray<FString> OptionsHi;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "RTO") int32 Correct = 0;
};

UENUM(BlueprintType)
enum class EBharatDrivingAssist : uint8
{
	Off,
	Low,
	Medium,
	Full
};

UENUM(BlueprintType)
enum class EBharatVehiclePanel : uint8
{
	Front,
	Rear,
	Left,
	Right,
	Windscreen,
	Roof,
	MAX UMETA(Hidden)
};

UENUM(BlueprintType)
enum class EBharatBreakdown : uint8
{
	None,
	Puncture,
	Overheated,
	BatteryDead,
	EngineFailure,
	Waterlogged,
	OutOfFuel
};

UENUM(BlueprintType)
enum class EBharatIndicator : uint8
{
	Off,
	Left,
	Right,
	Hazard
};

/** One crash, decided by the server from the physics contact. */
USTRUCT(BlueprintType)
struct BHARAT_API FBharatCrashInfo
{
	GENERATED_BODY()

	/** Sudden change of speed, the number that hurts people. */
	UPROPERTY(BlueprintReadOnly, Category = "Crash") float DeltaVKmh = 0.f;
	/** Speed just before the crash. */
	UPROPERTY(BlueprintReadOnly, Category = "Crash") float SpeedKmh = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Crash") FVector_NetQuantize Location = FVector::ZeroVector;
	UPROPERTY(BlueprintReadOnly, Category = "Crash") EBharatVehiclePanel Panel = EBharatVehiclePanel::Front;
	UPROPERTY(BlueprintReadOnly, Category = "Crash") TWeakObjectPtr<AActor> OtherActor;
	/** The other vehicle's driver when that driver caused it; null when this driver or nobody did. */
	UPROPERTY(BlueprintReadOnly, Category = "Crash") TWeakObjectPtr<APawn> AtFault;
};

struct BHARAT_API FBharatVehicleStatics
{
	static const FBharatVehicleRow* FindVehicle(const UObject* WorldContext, FName RowId);
	static const FBharatVehiclePhysicsRow& FindPhysics(const UObject* WorldContext, FName RowId);
	static const FBharatSurfaceRow& FindSurface(const UObject* WorldContext, FName SurfaceId);
	static const FBharatBreakdownRow& FindBreakdown(const UObject* WorldContext, EBharatVehicleClass Class);

	static EBharatVehicleClass ClassFromId(const FString& Id);
	static FName ClassToId(EBharatVehicleClass Class);
	static EBharatLicenceClass LicenceFromId(const FString& Id);
	static FName LicenceToId(EBharatLicenceClass Class);

	static bharat::rules::EVehicleClass ToRules(EBharatVehicleClass Class);
	static bharat::rules::ELicenceClass ToRules(EBharatLicenceClass Class);
	static bharat::rules::EGearboxKind GearboxFromId(const FString& Id);
	/** "fuel_petrol_l", "fuel_diesel_l" or "fuel_cng_kg": the priced item for this fuel. */
	static FString FuelItem(const FString& Fuel);
	/** Cars and service vehicles have a body around the people; autos and two-wheelers do not. */
	static bool IsEnclosed(EBharatVehicleClass Class) { return Class == EBharatVehicleClass::Car || Class == EBharatVehicleClass::Service; }
};
