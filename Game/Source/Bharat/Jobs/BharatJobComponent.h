// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Jobs/BharatJobTypes.h"

#include "BharatJobComponent.generated.h"

class ABharatVendorCart;
class UBharatJobBase;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBharatActiveJobChanged, FName, JobId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBharatTaskStateChanged, const FBharatJobTaskState&, State);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBharatTaskPaid, const FBharatJobPayment&, Payment);

/**
 * The worker's side of a job on every character: active job and task state for the HUD, the requests a client may make,
 * and the requests customers make to a worker (hail a ride, agree to a repair, buy at a cart).
 */
UCLASS(ClassGroup = (Bharat), meta = (BlueprintSpawnableComponent))
class BHARAT_API UBharatJobComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBharatJobComponent();

	static UBharatJobComponent* Get(const AActor* Character);

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION(BlueprintPure, Category = "Bharat|Jobs") FName GetActiveJob() const { return ActiveJob; }
	UFUNCTION(BlueprintPure, Category = "Bharat|Jobs") const FBharatJobTaskState& GetTaskState() const { return TaskState; }
	UFUNCTION(BlueprintPure, Category = "Bharat|Jobs") UBharatJobBase* GetJob() const { return Job; }

	// ---- Worker requests
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Bharat|Jobs") void ServerStartShift(FName JobId);
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Bharat|Jobs") void ServerEndShift();
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Bharat|Jobs") void ServerJobAction(const FBharatJobActionRequest& Request);

	// ---- Customer requests
	/** A passenger sitting in an on-duty auto names where to go. */
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Bharat|Jobs") void ServerRequestRide(FVector Destination);
	/** The owner of a vehicle agrees to the repair a mechanic proposed, with a tip from their own wallet. */
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Bharat|Jobs") void ServerApproveRepair(APawn* Mechanic, int32 Tip);
	/** Buys at a player's cart. UnitPriceSeen is what the customer's screen showed; a changed price cancels the sale. */
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Bharat|Jobs") void ServerBuyFromCart(ABharatVendorCart* Cart, FName ItemId, int32 Quantity, int32 UnitPriceSeen);

	UFUNCTION(Client, Reliable) void ClientTaskPaid(const FBharatJobPayment& Payment);

	// ---- Server
	void BeginJob(FName JobId, TSubclassOf<UBharatJobBase> JobClass);
	void FinishJob();

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Jobs") FBharatActiveJobChanged OnActiveJobChanged;
	UPROPERTY(BlueprintAssignable, Category = "Bharat|Jobs") FBharatTaskStateChanged OnTaskStateChanged;
	UPROPERTY(BlueprintAssignable, Category = "Bharat|Jobs") FBharatTaskPaid OnTaskPaid;

protected:
	friend class UBharatJobBase;

	UFUNCTION() void OnRep_ActiveJob();
	UFUNCTION() void OnRep_TaskState();

	/** Public: others see that this is an auto driver or a vendor. */
	UPROPERTY(ReplicatedUsing = OnRep_ActiveJob) FName ActiveJob;
	UPROPERTY(ReplicatedUsing = OnRep_TaskState) FBharatJobTaskState TaskState;

	/** Server only. */
	UPROPERTY() TObjectPtr<UBharatJobBase> Job;

private:
	float SampleAccumulator = 0.f;
};
