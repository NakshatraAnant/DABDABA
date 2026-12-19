// Copyright DABDABA. All rights reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "Vehicles/DabdabaVehicleTypes.h"

#include "DabdabaVehicleFuelComponent.generated.h"

class ADabdabaCharacter;
class ADabdabaVehiclePawn;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FDabdabaFuelChanged, float, Units, bool, bReserve);

/** Tank of a vehicle: litres, or kilograms for CNG. The server burns it and fills it; clients read the gauge. */
UCLASS(ClassGroup = (Dabdaba))
class DABDABA_API UDabdabaVehicleFuelComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDabdabaVehicleFuelComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Sets the tank and consumption from the rows. Server also fills it to StartFraction. */
	void Configure(const FDabdabaVehicleRow& Row, const FDabdabaVehiclePhysicsRow& Physics, float StartFraction);

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Vehicle")
	float GetUnits() const { return Units; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Vehicle")
	float GetTankUnits() const { return TankUnits; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Vehicle")
	bool IsEmpty() const { return Units <= 0.f; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Vehicle")
	bool IsReserve() const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Vehicle")
	float GetRangeKm() const;

	/** The priced item this vehicle needs ("fuel_petrol_l"). */
	const FString& GetFuelItem() const { return FuelItem; }

	/** Server: burns fuel for a step of driving. */
	void Consume(float DistanceKm, float EngineLoad, float PayloadKg, float Seconds);

	/**
	 * Server: sells up to RequestedUnits to a player. The server works out how many whole units fit, Nakama prices
	 * them (srv_charge) and the fuel goes in only when the money has moved. Returns false with a reason when refused.
	 */
	bool RequestRefuel(ADabdabaCharacter* Buyer, float RequestedUnits, bool bPayFromBank, FText& OutReason);

	double GetExactUnits() const { return ExactUnits; }

	/** Server: sets the tank directly (spawning, debug). */
	void SetUnits(float NewUnits);

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Vehicle")
	FDabdabaFuelChanged OnFuelChanged;

private:
	UFUNCTION()
	void OnRep_Units();

	/** Sent in steps of 1% of the tank, not every tick. */
	UPROPERTY(ReplicatedUsing = OnRep_Units)
	float Units = 0.f;

	/** Exact server value; Units follows it in steps. */
	double ExactUnits = 0.0;
	float TankUnits = 40.f;
	EDabdabaVehicleClass Class = EDabdabaVehicleClass::Car;
	dabdaba::rules::FFuelModel Model;
	FString FuelItem;
	bool bRefuelPending = false;
};
