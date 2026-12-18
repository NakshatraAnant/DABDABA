// Copyright Bharat project. All rights reserved.

#pragma once

#include "ActiveGameplayEffectHandle.h"
#include "Character/BharatCharacterTypes.h"
#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "Core/BharatTypes.h"
#include "Rules/InjuryRules.h"

#include "BharatInjuryComponent.generated.h"

class ABharatCharacter;
class FJsonObject;
class UBharatAbilitySystemComponent;
struct FOnAttributeChangeData;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FBharatInjuryEvent);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBharatHospitalEvent, bool, bMemoryLoss);

/**
 * Body damage, bleeding, fractures, head injuries, the downed state and hospital treatment (docs/01_Game_design.md,
 * "Health and injuries" and "Death"). Server-authoritative: every state change happens on the server and replicates.
 * Hit and crash resolution is in BharatRules (bharat::rules::injury); every number comes from injuries.json and
 * economy.json.
 */
UCLASS(ClassGroup = (Bharat), meta = (BlueprintSpawnableComponent))
class BHARAT_API UBharatInjuryComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBharatInjuryComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// --- Server: damage ---

	/** Server: one validated hit on a body part (FBharatDamageEvent comes from Combat, Vehicles or the world). */
	void ApplyBodyDamage(const FBharatDamageEvent& Event);

	/** Server: injuries from a crash at SpeedKmh; helmet and seatbelt are read from the owning character. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Bharat|Injury")
	void ApplyCrashInjuries(float SpeedKmh, bool bEnclosedVehicle);

	/** Server: plain health loss with no wound (starvation, environment). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Bharat|Injury")
	void ApplyHealthLoss(float Amount);

	// --- Server: treatment ---

	/** Server: a first-aid kit was used: every bleeding wound is bandaged and stops. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Bharat|Injury")
	void StopAllBleeding();

	/** Server: a medic revived the character on the spot with Health (0 uses injuries.json revive_health). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Bharat|Injury")
	void Revive(float Health = 0.f);

	/**
	 * Server: sends the character to hospital through ABharatGameMode::RespawnAtHospital. bByAmbulance adds the
	 * ambulance call-out to the bill; bMemoryLoss applies the roleplay memory-loss rule.
	 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Bharat|Injury")
	void SendToHospital(bool bByAmbulance, bool bMemoryLoss);

	/**
	 * Server: called by ABharatGameMode::RespawnAtHospital after the character is placed at the hospital. Bills the
	 * treatment through srv_charge, heals, clears every wound and applies memory loss when it was requested.
	 */
	void CompleteHospitalTreatment();

	// --- Client requests (validated on the server) ---

	/** Uses one first-aid kit on Target (self when null). Takes first_aid_seconds; Target must stay within reach. */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Bharat|Injury")
	void ServerUseFirstAidKit(AActor* Target);

	/** Calls the ambulance for this character while downed. Arrives after ambulance_eta_seconds. */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Bharat|Injury")
	void ServerCallAmbulance();

	/** While downed and after giveup_after_seconds: stop waiting and wake in hospital (with memory loss). */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Bharat|Injury")
	void ServerChooseHospital();

	// --- Queries ---

	UFUNCTION(BlueprintPure, Category = "Bharat|Injury")
	bool IsDowned() const { return bDowned; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Injury")
	const TArray<FBharatBodyPartState>& GetBodyParts() const { return BodyParts; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Injury")
	FBharatBodyPartState GetBodyPart(EBharatBodyPart Part) const;

	UFUNCTION(BlueprintPure, Category = "Bharat|Injury")
	bool IsBleeding() const;

	UFUNCTION(BlueprintPure, Category = "Bharat|Injury")
	bool HasFracturedLeg() const;

	UFUNCTION(BlueprintPure, Category = "Bharat|Injury")
	bool HasFracturedArm() const;

	UFUNCTION(BlueprintPure, Category = "Bharat|Injury")
	bool HasHeadInjury() const;

	/** Walking speed multiplier from a broken leg (injuries.json fracture_leg speed_multiplier), 1 otherwise. */
	UFUNCTION(BlueprintPure, Category = "Bharat|Injury")
	float GetSpeedMultiplier() const;

	UFUNCTION(BlueprintPure, Category = "Bharat|Injury")
	bool BlocksSprint() const;

	UFUNCTION(BlueprintPure, Category = "Bharat|Injury")
	bool BlocksTwoWheeler() const;

	UFUNCTION(BlueprintPure, Category = "Bharat|Injury")
	bool BlocksAim() const;

	/** 0..1 screen blur from a head injury, for the HUD. */
	UFUNCTION(BlueprintPure, Category = "Bharat|Injury")
	float GetVisionBlur() const;

	/** Seconds until the downed window ends and the character wakes in hospital (0 when not downed). */
	UFUNCTION(BlueprintPure, Category = "Bharat|Injury")
	int32 GetDownedSecondsLeft() const;

	/** True from giveup_after_seconds into the downed window. */
	UFUNCTION(BlueprintPure, Category = "Bharat|Injury")
	bool CanChooseHospital() const;

	UFUNCTION(BlueprintPure, Category = "Bharat|Injury")
	bool IsAmbulanceOnTheWay() const { return AmbulanceArrivesAtUnix > 0; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Injury")
	int32 GetAmbulanceSecondsLeft() const;

	/** Owner only: true while the memory-loss roleplay rule applies (the HUD shows a reminder). */
	UFUNCTION(BlueprintPure, Category = "Bharat|Injury")
	bool IsMemoryLossActive() const;

	/** Wound counts and conditions in the shape the hospital bill uses. */
	bharat::rules::injury::FTreatmentNeeds BuildTreatmentNeeds(bool bAmbulance) const;

	// --- Persistence (srv_character_save "injuries") ---

	TSharedRef<FJsonObject> SaveState() const;
	void LoadState(const FJsonObject& State);

	/** True when the character was down (or waiting for hospital) when last saved: the game mode spawns at hospital. */
	bool NeedsHospitalOnJoin() const { return bPendingHospital || bDowned; }

	/** Test hook: makes hit rolls reproducible. */
	void SetRandomSeed(uint64 Seed) { Random = bharat::rules::injury::FInjuryRandom(Seed); }

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Injury")
	FBharatInjuryEvent OnDowned;

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Injury")
	FBharatInjuryEvent OnRevived;

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Injury")
	FBharatInjuryEvent OnInjuriesChanged;

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Injury")
	FBharatHospitalEvent OnHospitalDischarged;

protected:
	UFUNCTION()
	void OnRep_BodyParts();

	UFUNCTION()
	void OnRep_Downed();

private:
	ABharatCharacter* GetBharatCharacter() const;
	UBharatAbilitySystemComponent* GetAbilitySystem() const;
	int64 NowUnix() const;
	bool HasAuthority() const;
	/** Server, and the owner may be hurt: history missions protect civilians and scripted characters with SetCanBeDamaged(false). */
	bool AcceptsDamage() const;

	void LoadTuning();
	void BindAttributeWatch();
	void HandleVitalChanged(const FOnAttributeChangeData& Data);

	void ApplyOutcome(const bharat::rules::injury::FHitOutcome& Outcome);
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
	TArray<FBharatBodyPartState> BodyParts;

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

	bharat::rules::injury::FInjuryTuning Tuning;
	std::vector<bharat::rules::injury::FCrashBand> CrashBands;
	bharat::rules::injury::FTreatmentItems TreatmentItems;
	bharat::rules::injury::FInjuryRandom Random{0x9E3779B97F4A7C15ull};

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
