// Copyright Dabdaba project. All rights reserved.

#pragma once

#include "Character/DabdabaCharacterTypes.h"
#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "Rules/NeedsRules.h"

#include "DabdabaNeedsComponent.generated.h"

class ADabdabaCharacter;
class FJsonObject;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FDabdabaNeedsEvent);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FDabdabaItemConsumedEvent, FName, ItemId, bool, bSuccess);

/**
 * Hunger, thirst, energy and hygiene, each 0..100 (docs/01_Game_design.md, "Needs"). The server drains them once a
 * second with the DabdabaRules needs rules and the numbers of needs.json; the owner sees the exact values, everyone else
 * only sees whether NPCs react to the character.
 */
UCLASS(ClassGroup = (Dabdaba), meta = (BlueprintSpawnableComponent))
class DABDABA_API UDabdabaNeedsComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDabdabaNeedsComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** 0 (empty) to 100 (full). Meaningful on the server and for the owning player. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Needs")
	float GetNeed(EDabdabaNeed Need) const;

	/** Combined effects of all four needs: stamina, screen-edge blur, slower reactions, NPC reactions, job refusal. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Needs")
	const FDabdabaNeedsEffects& GetEffects() const { return Effects; }

	/** Replicated to everyone: shopkeepers and passers-by comment on an unwashed character. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Needs")
	bool DoNpcsReact() const { return bNpcReacts; }

	/** Server: the job counter refuses a character in this state. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Needs")
	bool IsRefusedForWork() const { return Effects.bJobRefusal; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Needs")
	bool IsSleeping() const { return bSleeping; }

	/** Server: adds points to needs directly (a wash at a public tap, a roleplay meal). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Dabdaba|Needs")
	void AddToNeeds(float Hunger, float Thirst, float Energy, float Hygiene);

	/** Server: applies the effects_* columns of a prices.json item that has already been paid for or consumed. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Dabdaba|Needs")
	bool ApplyItemEffects(FName ItemId);

	/** Server: lying in a bed (home, dharamshala, barracks). Ends on StopSleeping, damage or collapse. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Dabdaba|Needs")
	void StartSleeping();

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Dabdaba|Needs")
	void StopSleeping();

	/** Eats, drinks or uses one ItemId from the inventory. Nakama removes the item first; then the effects apply. */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Dabdaba|Needs")
	void ServerConsumeItem(FName ItemId);

	/** Wakes up (the player pressed a move key or the wake button). */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Dabdaba|Needs")
	void ServerWakeUp();

	/** Server: advances the needs by DeltaSeconds of real time. The 1 Hz timer calls this; tests call it directly. */
	void AdvanceNeeds(double DeltaSeconds);

	/** Server: sets one need (debug command, tests, loading). */
	void SetNeed(EDabdabaNeed Need, float Value);

	TSharedRef<FJsonObject> SaveState() const;
	void LoadState(const FJsonObject& State);

	/** Fires on the server and the owner whenever values or effects changed. */
	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Needs")
	FDabdabaNeedsEvent OnNeedsChanged;

	/** Fires on the owner when ServerConsumeItem finished. */
	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Needs")
	FDabdabaItemConsumedEvent OnItemConsumed;

protected:
	UFUNCTION()
	void OnRep_Values();

	UFUNCTION(Client, Reliable)
	void ClientItemConsumed(FName ItemId, bool bSuccess);

private:
	ADabdabaCharacter* GetDabdabaCharacter() const;
	bool HasAuthority() const { return GetOwner() && GetOwner()->HasAuthority(); }
	void TickNeeds();
	bool IsHot() const;
	void EnsureConfig();
	void PublishState();
	void RefreshEffects();

	/** EDabdabaNeed order, 0..100 in 1/100 steps so the owner's bars move smoothly at little bandwidth. */
	UPROPERTY(ReplicatedUsing = OnRep_Values)
	TArray<uint16> ReplicatedValues;

	UPROPERTY(Replicated)
	bool bNpcReacts = false;

	UPROPERTY(Replicated)
	bool bSleeping = false;

	FDabdabaNeedsEffects Effects;
	dabdaba::rules::FNeedsState State;
	dabdaba::rules::FNeedsConfig Config;
	float HeatThresholdC = 32.f;
	bool bConfigLoaded = false;
	bool bConsuming = false;
	FTimerHandle DrainTimer;
};
