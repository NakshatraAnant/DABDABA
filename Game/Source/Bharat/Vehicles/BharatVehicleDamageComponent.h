// Copyright [Working title]. All rights reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "Vehicles/BharatVehicleTypes.h"

#include "BharatVehicleDamageComponent.generated.h"

class ABharatCharacter;

/** Condition of a vehicle as every phone sees it. Healths are 0..1. */
USTRUCT(BlueprintType)
struct BHARAT_API FBharatVehicleCondition
{
	GENERATED_BODY()

	/** One entry per EBharatVehiclePanel. */
	UPROPERTY(BlueprintReadOnly, Category = "Vehicle") TArray<float> Panels;
	UPROPERTY(BlueprintReadOnly, Category = "Vehicle") float Engine = 1.f;
	UPROPERTY(BlueprintReadOnly, Category = "Vehicle") float Radiator = 1.f;
	UPROPERTY(BlueprintReadOnly, Category = "Vehicle") float Battery = 1.f;
	/** 0 new, 1 bald. */
	UPROPERTY(BlueprintReadOnly, Category = "Vehicle") float TyreWear = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Vehicle") float KmSinceService = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Vehicle") uint8 EngineTemperatureC = 30;
	/** Bit per EBharatVehiclePanel whose part has come off (bumpers, doors, windscreen). */
	UPROPERTY(BlueprintReadOnly, Category = "Vehicle") uint8 DetachedParts = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Vehicle") EBharatBreakdown Breakdown = EBharatBreakdown::None;

	bool IsDetached(EBharatVehiclePanel Panel) const { return (DetachedParts & (1 << static_cast<uint8>(Panel))) != 0; }
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBharatVehicleConditionChanged, const FBharatVehicleCondition&, Condition);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBharatVehicleBreakdownEvent, EBharatBreakdown, Breakdown, EBharatBreakdown, Previous);

/**
 * Panels, engine, radiator, battery, tyres and breakdowns. Only the server changes it. Clients drive the morph
 * targets "Dent_Front", "Dent_Rear", ... and hide the bones "Part_Front", ... of the vehicle mesh from it.
 */
UCLASS(ClassGroup = (Bharat))
class BHARAT_API UBharatVehicleDamageComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBharatVehicleDamageComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	void Configure(const FBharatVehicleRow& Row, const FBharatVehiclePhysicsRow& Physics, const FBharatBreakdownRow& Breakdowns);

	UFUNCTION(BlueprintPure, Category = "Bharat|Vehicle")
	const FBharatVehicleCondition& GetCondition() const { return Condition; }

	/** Server: the exact state, which the replicated copy follows every few seconds. */
	const FBharatVehicleCondition& GetExactCondition() const { return Working; }

	/** Server: puts back a saved state after spawning. Heat and an empty tank are worked out afresh. */
	void Restore(const FBharatVehicleCondition& Saved);

	UFUNCTION(BlueprintPure, Category = "Bharat|Vehicle")
	EBharatBreakdown GetBreakdown() const { return Condition.Breakdown; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Vehicle")
	bool IsServiceDue() const { return Condition.KmSinceService >= ServiceIntervalKm; }

	/** 0..1 of the engine's torque left after damage, heat and breakdowns (0 = will not drive). */
	float GetPowerFactor() const;

	/** Server: panels, parts, engine and radiator after a crash. */
	void ApplyCrash(const FBharatCrashInfo& Crash);

	/** Server: wear, heat and random breakdowns for a step of driving. */
	void Advance(float DistanceKm, float EngineLoad, float SpeedKmh, float Seconds, float AmbientC, float SurfacePunctureRisk, bool bEngineOn);

	/** Server: the driver tries to start. False when the battery did not turn the engine. */
	bool TryStart();

	/** Server: water reached the engine intake. */
	void NotifyWaterlogged();

	void SetBreakdown(EBharatBreakdown NewBreakdown);

	/**
	 * Server: puts something right. Kinds are the mechanic job's: puncture, battery, body_panel, engine, radiator,
	 * full_service, tune. False for an unknown kind.
	 */
	bool ApplyRepair(FName Kind);

	/** Server: pays a garage item through srv_charge, then repairs. Returns false with a reason when refused. */
	bool RequestPaidRepair(ABharatCharacter* Buyer, const FString& ItemId, bool bPayFromBank, FText& OutReason);

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Vehicle")
	FBharatVehicleConditionChanged OnConditionChanged;

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Vehicle")
	FBharatVehicleBreakdownEvent OnBreakdown;

	/** Replaces the random draw (tests). Returns 0..1. */
	TFunction<float()> RandomUnit;

private:
	UFUNCTION()
	void OnRep_Condition(const FBharatVehicleCondition& Previous);

	void PublishNow();
	void ApplyVisuals() const;
	bool Roll(double Probability) const;

	UPROPERTY(ReplicatedUsing = OnRep_Condition)
	FBharatVehicleCondition Condition;

	/** Server working copy; published every few seconds or at once when something broke. */
	FBharatVehicleCondition Working;
	double TemperatureC = 30.0;
	float SecondsSincePublish = 0.f;

	float ServiceIntervalKm = 5000.f;
	float PanelRobustnessKmh = 60.f;
	FString ServiceItem;
	bharat::rules::FBreakdownRates Rates;
	bharat::rules::FEngineHeatParams Heat;
	float TyreWearPerKm = 0.f;
	float BatteryWearPerKm = 0.f;
	bool bPaymentPending = false;
};
