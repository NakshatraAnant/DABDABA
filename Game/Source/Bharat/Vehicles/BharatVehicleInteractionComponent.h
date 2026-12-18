// Copyright [Working title]. All rights reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "Vehicles/BharatVehicleDocumentsComponent.h"

#include "BharatVehicleInteractionComponent.generated.h"

class ABharatCharacter;
class ABharatFuelPump;
class ABharatVehiclePawn;
class ABharatVehicleServicePoint;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBharatVehicleMessage, const FText&, Message);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBharatDocumentsShown, const FBharatVehicleDocuments&, Documents, const FText&, DriverName);

/**
 * What a player does to vehicles: get in and out, lock, fill up, have it serviced, put on a seatbelt, show papers. On
 * ABharatPlayerController, because the controller is the one thing a player keeps while walking and while driving.
 * Every RPC is re-checked on the server: distance, seat, ownership and state.
 */
UCLASS(ClassGroup = (Bharat))
class BHARAT_API UBharatVehicleInteractionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBharatVehicleInteractionComponent();

	/** The player's body, seated or not. */
	ABharatCharacter* GetCharacter() const;
	/** The vehicle the player sits in. */
	UFUNCTION(BlueprintPure, Category = "Bharat|Vehicle")
	ABharatVehiclePawn* GetVehicle() const;

	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Bharat|Vehicle")
	void ServerEnterVehicle(ABharatVehiclePawn* Vehicle, int32 Seat);

	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Bharat|Vehicle")
	void ServerExitVehicle();

	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Bharat|Vehicle")
	void ServerSetUpright(ABharatVehiclePawn* Vehicle);

	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Bharat|Vehicle")
	void ServerSetLocked(ABharatVehiclePawn* Vehicle, bool bLocked);

	/** Units are litres or kilograms; the pump sells whole units that fit. */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Bharat|Vehicle")
	void ServerRefuel(ABharatFuelPump* Pump, ABharatVehiclePawn* Vehicle, float Units, bool bPayFromBank);

	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Bharat|Vehicle")
	void ServerService(ABharatVehicleServicePoint* Garage, ABharatVehiclePawn* Vehicle, const FString& ItemId, bool bPayFromBank);

	/**
	 * Brings one of the player's vehicles (an id from inventory_list) to the garage exit. One at a time: their other
	 * vehicle is parked if it stands empty. A vehicle left elsewhere in the city is towed here.
	 */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Bharat|Vehicle")
	void ServerTakeOutVehicle(ABharatVehicleServicePoint* Garage, const FString& VehicleId);

	/** Parks the player's own empty vehicle in the garage. */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Bharat|Vehicle")
	void ServerStoreVehicle(ABharatVehicleServicePoint* Garage, ABharatVehiclePawn* Vehicle);

	/** A police officer on duty asks a stopped driver for papers. The answer also fines what is missing. */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Bharat|Vehicle")
	void ServerCheckDocuments(ABharatVehiclePawn* Vehicle);

	/** A police officer fines a driver for an offence that was really seen (UBharatTrafficLawSubsystem keeps the list). */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Bharat|Vehicle")
	void ServerFineDriver(ABharatVehiclePawn* Vehicle, FName OffenceId);

	/** The phone UI opened or closed on this player's screen: using it while driving is an offence. */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Bharat|Vehicle")
	void ServerSetPhoneInUse(bool bInUse);

	/** The client asks after a fuel_topup ad was verified. Nakama says whether a reward is really waiting. */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Bharat|Vehicle")
	void ServerCollectFuelReward();

	/** Server: pours a waiting reward into the vehicle the player drives; keeps it until there is one. */
	void ApplyFuelReward();

	virtual void BeginPlay() override;

	/** Server: shows papers on this player's screen (the officer's and the driver's). */
	void ShowDocuments(const FBharatVehicleDocuments& Documents, const FText& DriverName);

	/** Server: a short line on this player's screen. */
	void Tell(const FText& Message);

	/** Why something was refused, or what happened (client). */
	UPROPERTY(BlueprintAssignable, Category = "Bharat|Vehicle")
	FBharatVehicleMessage OnMessage;

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Vehicle")
	FBharatDocumentsShown OnDocumentsShown;

private:
	UFUNCTION(Client, Reliable)
	void ClientTell(const FText& Message);

	UFUNCTION(Client, Reliable)
	void ClientShowDocuments(const FBharatVehicleDocuments& Documents, const FText& DriverName);

	/** Rewards that the jail's own poll collected for this player. */
	UFUNCTION()
	void HandleOtherAdReward(APawn* Pawn, FName RewardId);

	bool IsNear(const AActor* Target, double RangeCm) const;

	/** Server: top-ups earned and not yet poured. */
	int32 WaitingFuelRewards = 0;
	bool bCollectingReward = false;
	/** Server: a reward may be waiting at Nakama. It is only collected while driving, so a disconnect never loses it. */
	bool bFuelRewardDue = true;
	bool bGaragePending = false;

	void FinishTakeOut(ABharatVehicleServicePoint* Garage, const FString& VehicleId, const struct FBharatRpcResult& Result);
	bool IsExitClear(const ABharatVehicleServicePoint& Garage, const AActor* Ignore) const;
};
