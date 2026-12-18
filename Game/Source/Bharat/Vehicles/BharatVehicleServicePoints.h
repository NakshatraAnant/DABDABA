// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Economy/BharatInteractable.h"
#include "GameFramework/Actor.h"

#include "BharatVehicleServicePoints.generated.h"

class UBoxComponent;
class UStaticMeshComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBharatServicePointUsed, AActor*, Point, APawn*, User);

/** Base of the fuel pump and the garage: a mesh, a box the context button can hit, and an event the UI opens on. */
UCLASS(Abstract)
class BHARAT_API ABharatVehiclePointBase : public AActor, public IBharatInteractable
{
	GENERATED_BODY()

public:
	ABharatVehiclePointBase();

	virtual bool CanInteract(APawn* User) const override;
	virtual void Interact(APawn* User) override;

	/** Owning client: the player pressed the context button here; the UI opens its sheet. */
	UPROPERTY(BlueprintAssignable, Category = "Bharat|Vehicle")
	FBharatServicePointUsed OnUsed;

protected:
	UPROPERTY(VisibleAnywhere, Category = "Bharat|Vehicle")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, Category = "Bharat|Vehicle")
	TObjectPtr<UBoxComponent> Reach;
};

/** A pump. Prices come from the Prices table and are charged by Nakama. */
UCLASS()
class BHARAT_API ABharatFuelPump : public ABharatVehiclePointBase
{
	GENERATED_BODY()

public:
	virtual FText GetInteractionLabel(APawn* User) const override;

	bool Sells(const FString& FuelItem) const { return FuelItems.Contains(FuelItem); }

	/** Price ids this pump sells. A CNG station sells only fuel_cng_kg. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bharat|Vehicle")
	TArray<FString> FuelItems = {TEXT("fuel_petrol_l"), TEXT("fuel_diesel_l")};
};

/** A garage or a roadside puncture shop. */
UCLASS()
class BHARAT_API ABharatVehicleServicePoint : public ABharatVehiclePointBase
{
	GENERATED_BODY()

public:
	virtual FText GetInteractionLabel(APawn* User) const override;

	bool Offers(const FString& ItemId) const { return Items.Contains(ItemId); }

	/** Where a vehicle taken out of the garage appears. */
	FTransform GetExitTransform() const { return Exit * GetActorTransform(); }

	/** Players take out and park their own vehicles here. Off for a roadside puncture shop. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bharat|Vehicle")
	bool bStoresVehicles = true;

	/** Relative to this actor: a clear spot about 6 m long, facing the road. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bharat|Vehicle", meta = (MakeEditWidget))
	FTransform Exit = FTransform(FVector(600.0, 0.0, 80.0));

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bharat|Vehicle")
	TArray<FString> Items = {TEXT("svc_vehicle_service_2w"), TEXT("svc_vehicle_service_3w"), TEXT("svc_vehicle_service_car"), TEXT("svc_puncture_repair"), TEXT("svc_battery_replace")};
};
