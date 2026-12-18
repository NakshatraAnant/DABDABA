// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Law/BharatLawTypes.h"
#include "Subsystems/WorldSubsystem.h"

#include "BharatLawSubsystem.generated.h"

class ABharatCharacter;
class ABharatSafeZoneVolume;
struct FBharatDamageEvent;
class UBharatFactionComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBharatFirLevelChanged, APawn*, Pawn, int32, NewLevel);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FBharatCrimeReported, APawn*, Offender, FName, CrimeId, FVector, Location, AActor*, Victim);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FBharatReputationDelta, APawn*, Pawn, int32, StreetDelta, int32, CivicDelta, FName, Reason);

/**
 * The law of one city server (docs/dev/CONTRACTS.md section 9): the crime registry from the Crimes table, FIR levels
 * through each character's wanted component, safe zones, the roster of on-duty police and the random-killing rule.
 * Server authoritative; on clients only the safe-zone queries are meaningful (for the HUD and predicted fire).
 */
UCLASS()
class BHARAT_API UBharatLawSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	/**
	 * A crime happened. Raises the offender's FIR level per the Crimes table and FIR cap, opens an evidence case,
	 * applies the reputation change and tells on-duty police if the level asks for it. Server only.
	 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Bharat|Law")
	void ReportCrime(APawn* Offender, FName CrimeId, const FVector& Location, AActor* Victim = nullptr);

	UFUNCTION(BlueprintPure, Category = "Bharat|Law")
	int32 GetFirLevel(const APawn* Pawn) const;

	UFUNCTION(BlueprintPure, Category = "Bharat|Law")
	bool IsInSafeZone(const FVector& Location) const;

	/** The zone containing the point, or nullptr. */
	UFUNCTION(BlueprintPure, Category = "Bharat|Law")
	ABharatSafeZoneVolume* FindSafeZone(const FVector& Location) const;

	UFUNCTION(BlueprintPure, Category = "Bharat|Law")
	int32 GetMaxFirLevel() const;

	/** On-duty player police, the number that scales NPC back-fill and gates heists. */
	UFUNCTION(BlueprintPure, Category = "Bharat|Law")
	int32 GetOnDutyPoliceCount() const;

	TArray<APawn*> GetOnDutyPoliceOfficers() const;

	/** Police pawns that can see things (player officers on duty and NPC police). */
	TArray<APawn*> GetAllPolicePawns() const;

	/**
	 * Called by Combat when a player downs another player. Decides whether the kill had a roleplay reason and, if not,
	 * applies the random-killing penalty and moderation flag through srv_heat_event.
	 */
	void HandlePlayerDowned(APawn* Killer, APawn* Victim);

	/** Whether the victim may currently be hurt or robbed by Attacker (new-player protection, safe zones). */
	UFUNCTION(BlueprintPure, Category = "Bharat|Law")
	bool CanPlayerHarm(const APawn* Attacker, const APawn* Victim) const;

	/**
	 * The one way to hurt a character: checks CanPlayerHarm, applies the hit and reports a defeated NPC to a running
	 * history mission. Combat, vehicles, explosions and fire all call this. Returns false when the hit was refused.
	 */
	bool DealDamage(APawn* Attacker, ABharatCharacter* Victim, const FBharatDamageEvent& Event);

	/** False inside a flashback mission, where fighting is the mission and not a crime. */
	bool IsCityLawActive() const;

	void RegisterSafeZone(ABharatSafeZoneVolume* Zone);
	void UnregisterSafeZone(ABharatSafeZoneVolume* Zone);
	void RegisterOfficer(UBharatFactionComponent* Faction);
	void UnregisterOfficer(UBharatFactionComponent* Faction);
	void RegisterNpcPolice(APawn* Pawn);
	void UnregisterNpcPolice(APawn* Pawn);

	/** Called by the wanted component when a level changes, so listeners and dispatch hear about it in one place. */
	void NotifyFirLevelChanged(APawn* Pawn, int32 NewLevel, int32 OldLevel);

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Law")
	FBharatFirLevelChanged OnFirLevelChanged;

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Law")
	FBharatCrimeReported OnCrimeReported;

	/** A crime changed someone's reputation (already applied to the progression component). For UI and analytics. */
	UPROPERTY(BlueprintAssignable, Category = "Bharat|Law")
	FBharatReputationDelta OnReputationDelta;

private:
	void ApplyReputation(APawn* Pawn, int32 StreetDelta, int32 CivicDelta, FName Reason);
	void SendHeatEvent(APawn* Pawn, const FString& Kind, const FString& Detail) const;
	void AlertPolice(APawn* Offender, int32 Level, FName CrimeId, const FVector& Location) const;

	TArray<TWeakObjectPtr<ABharatSafeZoneVolume>> SafeZones;
	TArray<TWeakObjectPtr<UBharatFactionComponent>> Officers;
	TArray<TWeakObjectPtr<APawn>> NpcPolice;
};
