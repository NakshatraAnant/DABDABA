// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "Jobs/DabdabaJobPoint.h"
#include "Jobs/DabdabaJobTypes.h"
#include "Subsystems/WorldSubsystem.h"

#include "DabdabaJobSubsystem.generated.h"

class ADabdabaCharacter;
class ADabdabaVendorCart;
class UDabdabaJobBase;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FDabdabaShiftEvent, ADabdabaCharacter*, Character, FName, JobId);
DECLARE_DELEGATE_OneParam(FDabdabaTaskReported, const FDabdabaJobPayment& /*Payment*/);

/**
 * Jobs on one city server (docs/dev/CONTRACTS.md section 9). Starts and ends shifts and reports measured facts to
 * srv_job_task; it never sends an amount. The gates here only give a quick answer: Nakama checks them again for each task.
 */
UCLASS()
class DABDABA_API UDabdabaJobSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Dabdaba|Jobs")
	bool StartShift(ADabdabaCharacter* Character, FName JobId, FText& OutReason);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Dabdaba|Jobs")
	void EndShift(ADabdabaCharacter* Character);

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Jobs")
	FName GetActiveJob(const ADabdabaCharacter* Character) const;

	/** Whether the character passes a job's gates, as far as this server knows (a permit is only known to Nakama). */
	dabdaba::rules::EJobGate CheckGates(const ADabdabaCharacter* Character, const FDabdabaJobRow& Row) const;

	/** Sends one task's measured facts. Grants the XP the backend answers with and tells the worker. */
	void ReportTask(ADabdabaCharacter* Character, FName JobId, const TSharedRef<FJsonObject>& Facts, FDabdabaTaskReported OnDone = FDabdabaTaskReported());

	/** A police bonus event (challan_issued, arrest, arrest_with_warrant, evidence_logged, case_closed). Ref must be unique. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Dabdaba|Jobs")
	void ReportPoliceBonus(APawn* Officer, FName Kind, const FString& Ref);

	/** An officer searched Target. Returns true when a street package was found (reports the crime and the loss). */
	bool HandleCourierSearched(APawn* Target, APawn* Officer);

	/**
	 * Tourist guides work at a heritage site after finishing its flashback and quiz (WS-H). The job board asks this
	 * before it offers guide work; the answer comes from UDabdabaHistorySubsystem.
	 */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Jobs")
	bool CanWorkAsGuide(FName PlaceId, FText& OutReason) const;

	void RegisterPoint(ADabdabaJobPoint* Point);
	void UnregisterPoint(ADabdabaJobPoint* Point);
	/** A random point of a kind between two distances (metres) from Near; falls back to the farthest one nearer than Max. */
	ADabdabaJobPoint* PickPoint(EDabdabaJobPointKind Kind, const FVector& Near, float MinM, float MaxM) const;
	ADabdabaJobPoint* FindNearestPoint(EDabdabaJobPointKind Kind, const FVector& Near, float MaxCm) const;

	void RegisterCart(ADabdabaVendorCart* Cart);
	void UnregisterCart(ADabdabaVendorCart* Cart);
	bool IsCartSpotFree(const FVector& Location) const;

	/** C++ class of a job id; null for unknown jobs. */
	static TSubclassOf<UDabdabaJobBase> GetJobClass(FName JobId);

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Jobs") FDabdabaShiftEvent OnShiftStarted;
	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Jobs") FDabdabaShiftEvent OnShiftEnded;

private:
	TArray<TWeakObjectPtr<ADabdabaJobPoint>> Points;
	TArray<TWeakObjectPtr<ADabdabaVendorCart>> Carts;
};
