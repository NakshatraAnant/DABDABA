// Copyright DABDABA. All rights reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "Vehicles/DabdabaVehicleTypes.h"

#include "DabdabaVehicleDocumentsComponent.generated.h"

class ADabdabaCharacter;
class FJsonObject;

/** What a police officer (or the driver's own phone) sees: the answer of srv_vehicle_documents. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaVehicleDocuments
{
	GENERATED_BODY()

	/** False while the backend has not answered; nobody is fined on missing information. */
	UPROPERTY(BlueprintReadOnly, Category = "Documents") bool bKnown = false;
	UPROPERTY(BlueprintReadOnly, Category = "Documents") bool bRegistered = false;
	UPROPERTY(BlueprintReadOnly, Category = "Documents") bool bDriverIsOwner = false;
	UPROPERTY(BlueprintReadOnly, Category = "Documents") FString Plate;
	UPROPERTY(BlueprintReadOnly, Category = "Documents") bool bInsuranceRequired = false;
	UPROPERTY(BlueprintReadOnly, Category = "Documents") bool bInsuranceValid = false;
	UPROPERTY(BlueprintReadOnly, Category = "Documents") bool bPucRequired = false;
	UPROPERTY(BlueprintReadOnly, Category = "Documents") bool bPucValid = false;
	UPROPERTY(BlueprintReadOnly, Category = "Documents") TArray<EDabdabaLicenceClass> FullLicences;
	UPROPERTY(BlueprintReadOnly, Category = "Documents") TArray<EDabdabaLicenceClass> LearnerLicences;
	/** Suspended, or waiting for the renewal fee after a suspension. */
	UPROPERTY(BlueprintReadOnly, Category = "Documents") bool bLicenceSuspended = false;
	UPROPERTY(BlueprintReadOnly, Category = "Documents") int32 UnpaidChallans = 0;

	dabdaba::rules::FLicenceHolding ToHolding() const;

	/** Reads the RPC answer. */
	static FDabdabaVehicleDocuments FromJson(const FJsonObject& Json);
};

DECLARE_DELEGATE_OneParam(FDabdabaDocumentsReady, const FDabdabaVehicleDocuments&);

/** Server: registration, insurance, PUC and the driver's licence, cached so a police stop does not wait twice. */
UCLASS(ClassGroup = (Dabdaba))
class DABDABA_API UDabdabaVehicleDocumentsComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDabdabaVehicleDocumentsComponent();

	/**
	 * Server: the papers of this vehicle together with Driver's licence. Answers at once from the cache, otherwise
	 * after srv_vehicle_documents. A failed call answers with bKnown=false.
	 */
	void RequestDocuments(ADabdabaCharacter* Driver, FDabdabaDocumentsReady OnReady);

	/** Last known papers for this driver (bKnown=false when never asked or too old). */
	FDabdabaVehicleDocuments GetCached(const ADabdabaCharacter* Driver) const;

	/** Forgets the cache (a licence was issued, a document bought). */
	void Invalidate();

	/** Learner rule: an L plate is shown (D-022). Set by the owner of the vehicle. */
	static dabdaba::rules::ELicenceCheck CheckDriver(const FDabdabaVehicleDocuments& Documents, EDabdabaLicenceClass Required, bool bLPlate, int32 Passengers);

private:
	FString CachedCharacterId;
	FDabdabaVehicleDocuments Cached;
	double CachedAtSeconds = -1.0;
	TArray<FDabdabaDocumentsReady> Waiting;
	FString PendingCharacterId;
};
