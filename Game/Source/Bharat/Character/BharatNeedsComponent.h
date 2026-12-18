// Copyright Bharat project. All rights reserved.

#pragma once

#include "Character/BharatCharacterTypes.h"
#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "Rules/NeedsRules.h"

#include "BharatNeedsComponent.generated.h"

class ABharatCharacter;
class FJsonObject;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FBharatNeedsEvent);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBharatItemConsumedEvent, FName, ItemId, bool, bSuccess);

/**
 * Hunger, thirst, energy and hygiene, each 0..100 (docs/01_Game_design.md, "Needs"). The server drains them once a
 * second with the BharatRules needs rules and the numbers of needs.json; the owner sees the exact values, everyone else
 * only sees whether NPCs react to the character.
 */
UCLASS(ClassGroup = (Bharat), meta = (BlueprintSpawnableComponent))
class BHARAT_API UBharatNeedsComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBharatNeedsComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** 0 (empty) to 100 (full). Meaningful on the server and for the owning player. */
	UFUNCTION(BlueprintPure, Category = "Bharat|Needs")
	float GetNeed(EBharatNeed Need) const;

	/** Combined effects of all four needs: stamina, screen-edge blur, slower reactions, NPC reactions, job refusal. */
	UFUNCTION(BlueprintPure, Category = "Bharat|Needs")
	const FBharatNeedsEffects& GetEffects() const { return Effects; }

	/** Replicated to everyone: shopkeepers and passers-by comment on an unwashed character. */
	UFUNCTION(BlueprintPure, Category = "Bharat|Needs")
	bool DoNpcsReact() const { return bNpcReacts; }

	/** Server: the job counter refuses a character in this state. */
	UFUNCTION(BlueprintPure, Category = "Bharat|Needs")
	bool IsRefusedForWork() const { return Effects.bJobRefusal; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Needs")
	bool IsSleeping() const { return bSleeping; }

	/** Server: adds points to needs directly (a wash at a public tap, a roleplay meal). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Bharat|Needs")
	void AddToNeeds(float Hunger, float Thirst, float Energy, float Hygiene);

	/** Server: applies the effects_* columns of a prices.json item that has already been paid for or consumed. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Bharat|Needs")
	bool ApplyItemEffects(FName ItemId);

	/** Server: lying in a bed (home, dharamshala, barracks). Ends on StopSleeping, damage or collapse. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Bharat|Needs")
	void StartSleeping();

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Bharat|Needs")
	void StopSleeping();

	/** Eats, drinks or uses one ItemId from the inventory. Nakama removes the item first; then the effects apply. */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Bharat|Needs")
	void ServerConsumeItem(FName ItemId);

	/** Wakes up (the player pressed a move key or the wake button). */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Bharat|Needs")
	void ServerWakeUp();

	/** Server: advances the needs by DeltaSeconds of real time. The 1 Hz timer calls this; tests call it directly. */
	void AdvanceNeeds(double DeltaSeconds);

	/** Server: sets one need (debug command, tests, loading). */
	void SetNeed(EBharatNeed Need, float Value);

	TSharedRef<FJsonObject> SaveState() const;
	void LoadState(const FJsonObject& State);

	/** Fires on the server and the owner whenever values or effects changed. */
	UPROPERTY(BlueprintAssignable, Category = "Bharat|Needs")
	FBharatNeedsEvent OnNeedsChanged;

	/** Fires on the owner when ServerConsumeItem finished. */
	UPROPERTY(BlueprintAssignable, Category = "Bharat|Needs")
	FBharatItemConsumedEvent OnItemConsumed;

protected:
	UFUNCTION()
	void OnRep_Values();

	UFUNCTION(Client, Reliable)
	void ClientItemConsumed(FName ItemId, bool bSuccess);

private:
	ABharatCharacter* GetBharatCharacter() const;
	bool HasAuthority() const { return GetOwner() && GetOwner()->HasAuthority(); }
	void TickNeeds();
	bool IsHot() const;
	void EnsureConfig();
	void PublishState();
	void RefreshEffects();

	/** EBharatNeed order, 0..100 in 1/100 steps so the owner's bars move smoothly at little bandwidth. */
	UPROPERTY(ReplicatedUsing = OnRep_Values)
	TArray<uint16> ReplicatedValues;

	UPROPERTY(Replicated)
	bool bNpcReacts = false;

	UPROPERTY(Replicated)
	bool bSleeping = false;

	FBharatNeedsEffects Effects;
	bharat::rules::FNeedsState State;
	bharat::rules::FNeedsConfig Config;
	float HeatThresholdC = 32.f;
	bool bConfigLoaded = false;
	bool bConsuming = false;
	FTimerHandle DrainTimer;
};
