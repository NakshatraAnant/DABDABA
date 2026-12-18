// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "Jobs/BharatJobPoint.h"
#include "Jobs/BharatJobTypes.h"
#include "Subsystems/WorldSubsystem.h"

#include "BharatJobSubsystem.generated.h"

class ABharatCharacter;
class ABharatVendorCart;
class UBharatJobBase;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBharatShiftEvent, ABharatCharacter*, Character, FName, JobId);
DECLARE_DELEGATE_OneParam(FBharatTaskReported, const FBharatJobPayment& /*Payment*/);

/**
 * Jobs on one city server (docs/dev/CONTRACTS.md section 9). Starts and ends shifts and reports measured facts to
 * srv_job_task; it never sends an amount. The gates here only give a quick answer: Nakama checks them again for each task.
 */
UCLASS()
class BHARAT_API UBharatJobSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Bharat|Jobs")
	bool StartShift(ABharatCharacter* Character, FName JobId, FText& OutReason);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Bharat|Jobs")
	void EndShift(ABharatCharacter* Character);

	UFUNCTION(BlueprintPure, Category = "Bharat|Jobs")
	FName GetActiveJob(const ABharatCharacter* Character) const;

	/** Whether the character passes a job's gates, as far as this server knows (a permit is only known to Nakama). */
	bharat::rules::EJobGate CheckGates(const ABharatCharacter* Character, const FBharatJobRow& Row) const;

	/** Sends one task's measured facts. Grants the XP the backend answers with and tells the worker. */
	void ReportTask(ABharatCharacter* Character, FName JobId, const TSharedRef<FJsonObject>& Facts, FBharatTaskReported OnDone = FBharatTaskReported());

	/** A police bonus event (challan_issued, arrest, arrest_with_warrant, evidence_logged, case_closed). Ref must be unique. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Bharat|Jobs")
	void ReportPoliceBonus(APawn* Officer, FName Kind, const FString& Ref);

	/** An officer searched Target. Returns true when a street package was found (reports the crime and the loss). */
	bool HandleCourierSearched(APawn* Target, APawn* Officer);

	/**
	 * Tourist guides work at a heritage site after finishing its flashback and quiz (WS-H). The job board asks this
	 * before it offers guide work; the answer comes from UBharatHistorySubsystem.
	 */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Jobs")
	bool CanWorkAsGuide(FName PlaceId, FText& OutReason) const;

	void RegisterPoint(ABharatJobPoint* Point);
	void UnregisterPoint(ABharatJobPoint* Point);
	/** A random point of a kind between two distances (metres) from Near; falls back to the farthest one nearer than Max. */
	ABharatJobPoint* PickPoint(EBharatJobPointKind Kind, const FVector& Near, float MinM, float MaxM) const;
	ABharatJobPoint* FindNearestPoint(EBharatJobPointKind Kind, const FVector& Near, float MaxCm) const;

	void RegisterCart(ABharatVendorCart* Cart);
	void UnregisterCart(ABharatVendorCart* Cart);
	bool IsCartSpotFree(const FVector& Location) const;

	/** C++ class of a job id; null for unknown jobs. */
	static TSubclassOf<UBharatJobBase> GetJobClass(FName JobId);

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Jobs") FBharatShiftEvent OnShiftStarted;
	UPROPERTY(BlueprintAssignable, Category = "Bharat|Jobs") FBharatShiftEvent OnShiftEnded;

private:
	TArray<TWeakObjectPtr<ABharatJobPoint>> Points;
	TArray<TWeakObjectPtr<ABharatVendorCart>> Carts;
};
