// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Law/BharatLawTypes.h"
#include "Subsystems/WorldSubsystem.h"

#include "BharatEvidenceSubsystem.generated.h"

class ABharatCctvCamera;
class ABharatEvidenceActor;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBharatEvidenceAdded, const FString&, CaseId, const FBharatEvidenceRecord&, Record);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBharatWarrantIssued, const FBharatWarrant&, Warrant);

/**
 * Evidence and cases (docs/01_Game_design.md "Real police procedure, compressed"; wanted.json "evidence").
 * A crime opens a case. CCTV cameras that see it record a 20 s clip and NPC witnesses in the radius may report it
 * (both attach at once); shell casings and fingerprints on touched vehicles stay in the world until a police player
 * collects them; players near the crime can file a statement. Evidence expires by game days. With enough points an
 * NPC judge grants an arrest warrant. Server only.
 */
UCLASS()
class BHARAT_API UBharatEvidenceSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/** Opens a case for a player offender and gathers automatic evidence. Returns the case id (empty for NPCs). */
	FString OpenCase(APawn* Offender, FName CrimeId, const FVector& Location, AActor* Victim);

	/** A shot was fired: leave a casing in the world (firearms only). */
	void RecordCasing(APawn* Shooter, FName WeaponRowId, const FVector& Location);

	/** A character touched a vehicle (entered, opened, drove): a fingerprint on it. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Bharat|Evidence")
	void RecordFingerprint(APawn* Toucher, AActor* Vehicle);

	/** An officer picks up a casing; it matches the shooter's open case. Returns true if it added evidence. */
	bool CollectEvidenceActor(APawn* Officer, ABharatEvidenceActor* Item);

	/** An officer dusts a vehicle for prints. Returns the number of cases that gained evidence. */
	int32 DustVehicle(APawn* Officer, AActor* Vehicle);

	/** A statement from a player who was near the crime. */
	bool AddPlayerReport(APawn* Reporter, APawn* Suspect);

	/** Asks the NPC judge for a warrant on a case. */
	bool RequestWarrant(APawn* Officer, const FString& CaseId, FText& OutReason);

	/** A valid (unexpired) warrant for this character, if any. */
	bool FindWarrant(const FString& SuspectCharacterId, FBharatWarrant& OutWarrant) const;

	/** Closes every open case of a character after an arrest. Returns the number closed. */
	int32 CloseCasesFor(const FString& SuspectCharacterId);

	/** Evidence points of one case now (expired evidence excluded). */
	int32 GetCasePoints(const FString& CaseId) const;

	/** Case board for police. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Evidence")
	TArray<FBharatCaseSummary> GetCaseSummaries() const;

	const FBharatCase* FindCase(const FString& CaseId) const;

	/** Whether any working CCTV camera can see this point (used to keep FIRs from clearing). */
	bool IsSeenByAnyCamera(const FVector& Point, const AActor* Ignore) const;

	void RegisterCamera(ABharatCctvCamera* Camera);
	void UnregisterCamera(ABharatCctvCamera* Camera);

	/** Drops expired evidence and empty, old cases. Public for tests and the debug command. */
	void PurgeExpired();

	/** Adds a record to a case (used internally and by tests). */
	void AddEvidence(const FString& CaseId, const FBharatEvidenceRecord& Record);

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Evidence")
	FBharatEvidenceAdded OnEvidenceAdded;

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Evidence")
	FBharatWarrantIssued OnWarrantIssued;

private:
	FBharatCase* FindLatestOpenCase(const FString& SuspectCharacterId);
	void PoliceBonus(APawn* Officer, const TCHAR* Kind, const FString& Ref) const;
	double SecondsPerGameDay() const;

	TMap<FString, FBharatCase> Cases;
	TArray<FBharatWarrant> Warrants;
	TArray<TWeakObjectPtr<ABharatCctvCamera>> Cameras;

	struct FFingerprint
	{
		FString CharacterId;
		int64 Unix = 0;
	};
	TMap<TWeakObjectPtr<AActor>, TArray<FFingerprint>> Fingerprints;

	FTimerHandle PurgeTimer;
	int32 NextId = 1;
};
