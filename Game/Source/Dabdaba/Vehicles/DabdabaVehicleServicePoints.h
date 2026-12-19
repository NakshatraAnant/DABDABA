// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Economy/DabdabaInteractable.h"
#include "GameFramework/Actor.h"

#include "DabdabaVehicleServicePoints.generated.h"

class UBoxComponent;
class UStaticMeshComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FDabdabaServicePointUsed, AActor*, Point, APawn*, User);

/** Base of the fuel pump and the garage: a mesh, a box the context button can hit, and an event the UI opens on. */
UCLASS(Abstract)
class DABDABA_API ADabdabaVehiclePointBase : public AActor, public IDabdabaInteractable
{
	GENERATED_BODY()

public:
	ADabdabaVehiclePointBase();

	virtual bool CanInteract(APawn* User) const override;
	virtual void Interact(APawn* User) override;

	/** Owning client: the player pressed the context button here; the UI opens its sheet. */
	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Vehicle")
	FDabdabaServicePointUsed OnUsed;

protected:
	UPROPERTY(VisibleAnywhere, Category = "Dabdaba|Vehicle")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, Category = "Dabdaba|Vehicle")
	TObjectPtr<UBoxComponent> Reach;
};

/** A pump. Prices come from the Prices table and are charged by Nakama. */
UCLASS()
class DABDABA_API ADabdabaFuelPump : public ADabdabaVehiclePointBase
{
	GENERATED_BODY()

public:
	virtual FText GetInteractionLabel(APawn* User) const override;

	bool Sells(const FString& FuelItem) const { return FuelItems.Contains(FuelItem); }

	/** Price ids this pump sells. A CNG station sells only fuel_cng_kg. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|Vehicle")
	TArray<FString> FuelItems = {TEXT("fuel_petrol_l"), TEXT("fuel_diesel_l")};
};

/** A garage or a roadside puncture shop. */
UCLASS()
class DABDABA_API ADabdabaVehicleServicePoint : public ADabdabaVehiclePointBase
{
	GENERATED_BODY()

public:
	virtual FText GetInteractionLabel(APawn* User) const override;

	bool Offers(const FString& ItemId) const { return Items.Contains(ItemId); }

	/** Where a vehicle taken out of the garage appears. */
	FTransform GetExitTransform() const { return Exit * GetActorTransform(); }

	/** Players take out and park their own vehicles here. Off for a roadside puncture shop. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|Vehicle")
	bool bStoresVehicles = true;

	/** Relative to this actor: a clear spot about 6 m long, facing the road. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|Vehicle", meta = (MakeEditWidget))
	FTransform Exit = FTransform(FVector(600.0, 0.0, 80.0));

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|Vehicle")
	TArray<FString> Items = {TEXT("svc_vehicle_service_2w"), TEXT("svc_vehicle_service_3w"), TEXT("svc_vehicle_service_car"), TEXT("svc_puncture_repair"), TEXT("svc_battery_replace")};
};
