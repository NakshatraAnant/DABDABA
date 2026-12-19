// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Law/DabdabaLawTypes.h"
#include "Subsystems/WorldSubsystem.h"

#include "DabdabaLawSubsystem.generated.h"

class ADabdabaCharacter;
class ADabdabaSafeZoneVolume;
struct FDabdabaDamageEvent;
class UDabdabaFactionComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FDabdabaFirLevelChanged, APawn*, Pawn, int32, NewLevel);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FDabdabaCrimeReported, APawn*, Offender, FName, CrimeId, FVector, Location, AActor*, Victim);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FDabdabaReputationDelta, APawn*, Pawn, int32, StreetDelta, int32, CivicDelta, FName, Reason);

/**
 * The law of one city server (docs/dev/CONTRACTS.md section 9): the crime registry from the Crimes table, FIR levels
 * through each character's wanted component, safe zones, the roster of on-duty police and the random-killing rule.
 * Server authoritative; on clients only the safe-zone queries are meaningful (for the HUD and predicted fire).
 */
UCLASS()
class DABDABA_API UDabdabaLawSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	/**
	 * A crime happened. Raises the offender's FIR level per the Crimes table and FIR cap, opens an evidence case,
	 * applies the reputation change and tells on-duty police if the level asks for it. Server only.
	 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Dabdaba|Law")
	void ReportCrime(APawn* Offender, FName CrimeId, const FVector& Location, AActor* Victim = nullptr);

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Law")
	int32 GetFirLevel(const APawn* Pawn) const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Law")
	bool IsInSafeZone(const FVector& Location) const;

	/** The zone containing the point, or nullptr. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Law")
	ADabdabaSafeZoneVolume* FindSafeZone(const FVector& Location) const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Law")
	int32 GetMaxFirLevel() const;

	/** On-duty player police, the number that scales NPC back-fill and gates heists. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Law")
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
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Law")
	bool CanPlayerHarm(const APawn* Attacker, const APawn* Victim) const;

	/**
	 * The one way to hurt a character: checks CanPlayerHarm, applies the hit and reports a defeated NPC to a running
	 * history mission. Combat, vehicles, explosions and fire all call this. Returns false when the hit was refused.
	 */
	bool DealDamage(APawn* Attacker, ADabdabaCharacter* Victim, const FDabdabaDamageEvent& Event);

	/** False inside a flashback mission, where fighting is the mission and not a crime. */
	bool IsCityLawActive() const;

	void RegisterSafeZone(ADabdabaSafeZoneVolume* Zone);
	void UnregisterSafeZone(ADabdabaSafeZoneVolume* Zone);
	void RegisterOfficer(UDabdabaFactionComponent* Faction);
	void UnregisterOfficer(UDabdabaFactionComponent* Faction);
	void RegisterNpcPolice(APawn* Pawn);
	void UnregisterNpcPolice(APawn* Pawn);

	/** Called by the wanted component when a level changes, so listeners and dispatch hear about it in one place. */
	void NotifyFirLevelChanged(APawn* Pawn, int32 NewLevel, int32 OldLevel);

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Law")
	FDabdabaFirLevelChanged OnFirLevelChanged;

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Law")
	FDabdabaCrimeReported OnCrimeReported;

	/** A crime changed someone's reputation (already applied to the progression component). For UI and analytics. */
	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Law")
	FDabdabaReputationDelta OnReputationDelta;

private:
	void ApplyReputation(APawn* Pawn, int32 StreetDelta, int32 CivicDelta, FName Reason);
	void SendHeatEvent(APawn* Pawn, const FString& Kind, const FString& Detail) const;
	void AlertPolice(APawn* Offender, int32 Level, FName CrimeId, const FVector& Location) const;

	TArray<TWeakObjectPtr<ADabdabaSafeZoneVolume>> SafeZones;
	TArray<TWeakObjectPtr<UDabdabaFactionComponent>> Officers;
	TArray<TWeakObjectPtr<APawn>> NpcPolice;
};
