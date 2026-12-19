// Copyright Dabdaba project. All rights reserved.

#pragma once

#include "ActiveGameplayEffectHandle.h"
#include "Character/DabdabaCharacterTypes.h"
#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "Core/DabdabaTypes.h"
#include "Rules/InjuryRules.h"

#include "DabdabaInjuryComponent.generated.h"

class ADabdabaCharacter;
class FJsonObject;
class UDabdabaAbilitySystemComponent;
struct FOnAttributeChangeData;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FDabdabaInjuryEvent);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDabdabaHospitalEvent, bool, bMemoryLoss);

/**
 * Body damage, bleeding, fractures, head injuries, the downed state and hospital treatment (docs/01_Game_design.md,
 * "Health and injuries" and "Death"). Server-authoritative: every state change happens on the server and replicates.
 * Hit and crash resolution is in DabdabaRules (dabdaba::rules::injury); every number comes from injuries.json and
 * economy.json.
 */
UCLASS(ClassGroup = (Dabdaba), meta = (BlueprintSpawnableComponent))
class DABDABA_API UDabdabaInjuryComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDabdabaInjuryComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// --- Server: damage ---

	/** Server: one validated hit on a body part (FDabdabaDamageEvent comes from Combat, Vehicles or the world). */
	void ApplyBodyDamage(const FDabdabaDamageEvent& Event);

	/** Server: injuries from a crash at SpeedKmh; helmet and seatbelt are read from the owning character. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Dabdaba|Injury")
	void ApplyCrashInjuries(float SpeedKmh, bool bEnclosedVehicle);

	/** Server: plain health loss with no wound (starvation, environment). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Dabdaba|Injury")
	void ApplyHealthLoss(float Amount);

	// --- Server: treatment ---

	/** Server: a first-aid kit was used: every bleeding wound is bandaged and stops. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Dabdaba|Injury")
	void StopAllBleeding();

	/** Server: a medic revived the character on the spot with Health (0 uses injuries.json revive_health). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Dabdaba|Injury")
	void Revive(float Health = 0.f);

	/**
	 * Server: sends the character to hospital through ADabdabaGameMode::RespawnAtHospital. bByAmbulance adds the
	 * ambulance call-out to the bill; bMemoryLoss applies the roleplay memory-loss rule.
	 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Dabdaba|Injury")
	void SendToHospital(bool bByAmbulance, bool bMemoryLoss);

	/**
	 * Server: called by ADabdabaGameMode::RespawnAtHospital after the character is placed at the hospital. Bills the
	 * treatment through srv_charge, heals, clears every wound and applies memory loss when it was requested.
	 */
	void CompleteHospitalTreatment();

	// --- Client requests (validated on the server) ---

	/** Uses one first-aid kit on Target (self when null). Takes first_aid_seconds; Target must stay within reach. */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Dabdaba|Injury")
	void ServerUseFirstAidKit(AActor* Target);

	/** Calls the ambulance for this character while downed. Arrives after ambulance_eta_seconds. */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Dabdaba|Injury")
	void ServerCallAmbulance();

	/** While downed and after giveup_after_seconds: stop waiting and wake in hospital (with memory loss). */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Dabdaba|Injury")
	void ServerChooseHospital();

	// --- Queries ---

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Injury")
	bool IsDowned() const { return bDowned; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Injury")
	const TArray<FDabdabaBodyPartState>& GetBodyParts() const { return BodyParts; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Injury")
	FDabdabaBodyPartState GetBodyPart(EDabdabaBodyPart Part) const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Injury")
	bool IsBleeding() const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Injury")
	bool HasFracturedLeg() const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Injury")
	bool HasFracturedArm() const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Injury")
	bool HasHeadInjury() const;

	/** Walking speed multiplier from a broken leg (injuries.json fracture_leg speed_multiplier), 1 otherwise. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Injury")
	float GetSpeedMultiplier() const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Injury")
	bool BlocksSprint() const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Injury")
	bool BlocksTwoWheeler() const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Injury")
	bool BlocksAim() const;

	/** 0..1 screen blur from a head injury, for the HUD. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Injury")
	float GetVisionBlur() const;

	/** Seconds until the downed window ends and the character wakes in hospital (0 when not downed). */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Injury")
	int32 GetDownedSecondsLeft() const;

	/** True from giveup_after_seconds into the downed window. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Injury")
	bool CanChooseHospital() const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Injury")
	bool IsAmbulanceOnTheWay() const { return AmbulanceArrivesAtUnix > 0; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Injury")
	int32 GetAmbulanceSecondsLeft() const;

	/** Owner only: true while the memory-loss roleplay rule applies (the HUD shows a reminder). */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Injury")
	bool IsMemoryLossActive() const;

	/** Wound counts and conditions in the shape the hospital bill uses. */
	dabdaba::rules::injury::FTreatmentNeeds BuildTreatmentNeeds(bool bAmbulance) const;

	// --- Persistence (srv_character_save "injuries") ---

	TSharedRef<FJsonObject> SaveState() const;
	void LoadState(const FJsonObject& State);

	/** True when the character was down (or waiting for hospital) when last saved: the game mode spawns at hospital. */
	bool NeedsHospitalOnJoin() const { return bPendingHospital || bDowned; }

	/** Test hook: makes hit rolls reproducible. */
	void SetRandomSeed(uint64 Seed) { Random = dabdaba::rules::injury::FInjuryRandom(Seed); }

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Injury")
	FDabdabaInjuryEvent OnDowned;

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Injury")
	FDabdabaInjuryEvent OnRevived;

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Injury")
	FDabdabaInjuryEvent OnInjuriesChanged;

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Injury")
	FDabdabaHospitalEvent OnHospitalDischarged;

protected:
	UFUNCTION()
	void OnRep_BodyParts();

	UFUNCTION()
	void OnRep_Downed();

private:
	ADabdabaCharacter* GetDabdabaCharacter() const;
	UDabdabaAbilitySystemComponent* GetAbilitySystem() const;
	int64 NowUnix() const;
	bool HasAuthority() const;
	/** Server, and the owner may be hurt: history missions protect civilians and scripted characters with SetCanBeDamaged(false). */
	bool AcceptsDamage() const;

	void LoadTuning();
	void BindAttributeWatch();
	void HandleVitalChanged(const FOnAttributeChangeData& Data);

	void ApplyOutcome(const dabdaba::rules::injury::FHitOutcome& Outcome);
	void RefreshBleedingEffect();
	void RefreshConditionEffects();
	void EnterDowned();
	void LeaveDowned();
	void HandleDownedExpired();
	void HandleAmbulanceArrived();
	void FinishFirstAid(TWeakObjectPtr<AActor> Target);
	void ChargeBillLine(const FString& CharacterId, const FString& ItemId, int32 Quantity, const FString& PayFrom);
	void NotifyOwner(const FText& Title, const FText& Body) const;
	void MarkChanged();
	void WakeOwner() const;

	UPROPERTY(ReplicatedUsing = OnRep_BodyParts)
	TArray<FDabdabaBodyPartState> BodyParts;

	UPROPERTY(ReplicatedUsing = OnRep_Downed)
	bool bDowned = false;

	UPROPERTY(Replicated)
	int64 DownedEndsAtUnix = 0;

	UPROPERTY(Replicated)
	int64 GiveUpAllowedAtUnix = 0;

	UPROPERTY(Replicated)
	int64 AmbulanceArrivesAtUnix = 0;

	UPROPERTY(Replicated)
	int64 MemoryLossUntilUnix = 0;

	/** Server: hospital transfer in progress (ambulance flag and memory-loss flag of the request). */
	bool bPendingHospital = false;
	bool bPendingByAmbulance = false;
	bool bPendingMemoryLoss = false;
	bool bFirstAidInProgress = false;
	/** Health and blood are set one after the other during treatment; the collapse check waits for both. */
	bool bApplyingTreatment = false;

	dabdaba::rules::injury::FInjuryTuning Tuning;
	std::vector<dabdaba::rules::injury::FCrashBand> CrashBands;
	dabdaba::rules::injury::FTreatmentItems TreatmentItems;
	dabdaba::rules::injury::FInjuryRandom Random{0x9E3779B97F4A7C15ull};

	FActiveGameplayEffectHandle BleedingHandle;
	FActiveGameplayEffectHandle DownedHandle;
	FActiveGameplayEffectHandle HeadInjuryHandle;
	FActiveGameplayEffectHandle LegFractureHandle;
	FActiveGameplayEffectHandle ArmFractureHandle;

	FTimerHandle DownedTimer;
	FTimerHandle AmbulanceTimer;
	FTimerHandle FirstAidTimer;
	FDelegateHandle HealthChangedHandle;
	FDelegateHandle BloodChangedHandle;
};
