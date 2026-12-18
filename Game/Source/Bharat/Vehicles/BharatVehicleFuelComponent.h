// Copyright [Working title]. All rights reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "Vehicles/BharatVehicleTypes.h"

#include "BharatVehicleFuelComponent.generated.h"

class ABharatCharacter;
class ABharatVehiclePawn;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBharatFuelChanged, float, Units, bool, bReserve);

/** Tank of a vehicle: litres, or kilograms for CNG. The server burns it and fills it; clients read the gauge. */
UCLASS(ClassGroup = (Bharat))
class BHARAT_API UBharatVehicleFuelComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBharatVehicleFuelComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Sets the tank and consumption from the rows. Server also fills it to StartFraction. */
	void Configure(const FBharatVehicleRow& Row, const FBharatVehiclePhysicsRow& Physics, float StartFraction);

	UFUNCTION(BlueprintPure, Category = "Bharat|Vehicle")
	float GetUnits() const { return Units; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Vehicle")
	float GetTankUnits() const { return TankUnits; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Vehicle")
	bool IsEmpty() const { return Units <= 0.f; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Vehicle")
	bool IsReserve() const;

	UFUNCTION(BlueprintPure, Category = "Bharat|Vehicle")
	float GetRangeKm() const;

	/** The priced item this vehicle needs ("fuel_petrol_l"). */
	const FString& GetFuelItem() const { return FuelItem; }

	/** Server: burns fuel for a step of driving. */
	void Consume(float DistanceKm, float EngineLoad, float PayloadKg, float Seconds);

	/**
	 * Server: sells up to RequestedUnits to a player. The server works out how many whole units fit, Nakama prices
	 * them (srv_charge) and the fuel goes in only when the money has moved. Returns false with a reason when refused.
	 */
	bool RequestRefuel(ABharatCharacter* Buyer, float RequestedUnits, bool bPayFromBank, FText& OutReason);

	double GetExactUnits() const { return ExactUnits; }

	/** Server: sets the tank directly (spawning, debug). */
	void SetUnits(float NewUnits);

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Vehicle")
	FBharatFuelChanged OnFuelChanged;

private:
	UFUNCTION()
	void OnRep_Units();

	/** Sent in steps of 1% of the tank, not every tick. */
	UPROPERTY(ReplicatedUsing = OnRep_Units)
	float Units = 0.f;

	/** Exact server value; Units follows it in steps. */
	double ExactUnits = 0.0;
	float TankUnits = 40.f;
	EBharatVehicleClass Class = EBharatVehicleClass::Car;
	bharat::rules::FFuelModel Model;
	FString FuelItem;
	bool bRefuelPending = false;
};
