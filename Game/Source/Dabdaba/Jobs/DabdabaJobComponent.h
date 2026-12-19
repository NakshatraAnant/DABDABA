// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Jobs/DabdabaJobTypes.h"

#include "DabdabaJobComponent.generated.h"

class ADabdabaVendorCart;
class UDabdabaJobBase;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDabdabaActiveJobChanged, FName, JobId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDabdabaTaskStateChanged, const FDabdabaJobTaskState&, State);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDabdabaTaskPaid, const FDabdabaJobPayment&, Payment);

/**
 * The worker's side of a job on every character: active job and task state for the HUD, the requests a client may make,
 * and the requests customers make to a worker (hail a ride, agree to a repair, buy at a cart).
 */
UCLASS(ClassGroup = (Dabdaba), meta = (BlueprintSpawnableComponent))
class DABDABA_API UDabdabaJobComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDabdabaJobComponent();

	static UDabdabaJobComponent* Get(const AActor* Character);

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Jobs") FName GetActiveJob() const { return ActiveJob; }
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Jobs") const FDabdabaJobTaskState& GetTaskState() const { return TaskState; }
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Jobs") UDabdabaJobBase* GetJob() const { return Job; }

	// ---- Worker requests
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Dabdaba|Jobs") void ServerStartShift(FName JobId);
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Dabdaba|Jobs") void ServerEndShift();
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Dabdaba|Jobs") void ServerJobAction(const FDabdabaJobActionRequest& Request);

	// ---- Customer requests
	/** A passenger sitting in an on-duty auto names where to go. */
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Dabdaba|Jobs") void ServerRequestRide(FVector Destination);
	/** The owner of a vehicle agrees to the repair a mechanic proposed, with a tip from their own wallet. */
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Dabdaba|Jobs") void ServerApproveRepair(APawn* Mechanic, int32 Tip);
	/** Buys at a player's cart. UnitPriceSeen is what the customer's screen showed; a changed price cancels the sale. */
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Dabdaba|Jobs") void ServerBuyFromCart(ADabdabaVendorCart* Cart, FName ItemId, int32 Quantity, int32 UnitPriceSeen);

	UFUNCTION(Client, Reliable) void ClientTaskPaid(const FDabdabaJobPayment& Payment);

	// ---- Server
	void BeginJob(FName JobId, TSubclassOf<UDabdabaJobBase> JobClass);
	void FinishJob();

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Jobs") FDabdabaActiveJobChanged OnActiveJobChanged;
	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Jobs") FDabdabaTaskStateChanged OnTaskStateChanged;
	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Jobs") FDabdabaTaskPaid OnTaskPaid;

protected:
	friend class UDabdabaJobBase;

	UFUNCTION() void OnRep_ActiveJob();
	UFUNCTION() void OnRep_TaskState();

	/** Public: others see that this is an auto driver or a vendor. */
	UPROPERTY(ReplicatedUsing = OnRep_ActiveJob) FName ActiveJob;
	UPROPERTY(ReplicatedUsing = OnRep_TaskState) FDabdabaJobTaskState TaskState;

	/** Server only. */
	UPROPERTY() TObjectPtr<UDabdabaJobBase> Job;

private:
	float SampleAccumulator = 0.f;
};
