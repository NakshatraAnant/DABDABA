// Copyright [Working title]. All rights reserved.
//
// Ability system of the character (GAS is a fixed choice: CLAUDE.md). Adds the C++ gameplay effects of the body and
// small helpers to apply them with SetByCaller magnitudes and granted tags.

#pragma once

#include "AbilitySystemComponent.h"
#include "CoreMinimal.h"
#include "GameplayEffect.h"

#include "BharatAbilitySystemComponent.generated.h"

/** Instant: SetByCaller Bharat.Data.Damage into IncomingDamage. */
UCLASS()
class BHARAT_API UBharatGE_Damage : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UBharatGE_Damage();
};

/**
 * Bleeding wound: infinite, every second takes SetByCaller Bharat.Data.HealthPerPeriod from Health and
 * Bharat.Data.BloodPerPeriod from BloodVolume, until a first-aid kit or the hospital removes it.
 */
UCLASS()
class BHARAT_API UBharatGE_Bleeding : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UBharatGE_Bleeding();

	static constexpr float PeriodSeconds = 1.f;
};

/** Broken bone: infinite, grants Injury.Fracture.Arm or .Leg (added to the spec) until hospital treatment. */
UCLASS()
class BHARAT_API UBharatGE_Fracture : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UBharatGE_Fracture();
};

/** Head injury: infinite, grants Injury.Head; the HUD blurs vision while the tag is present. */
UCLASS()
class BHARAT_API UBharatGE_HeadInjury : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UBharatGE_HeadInjury();
};

/** Collapsed: infinite, grants State.Downed until revived or treated. */
UCLASS()
class BHARAT_API UBharatGE_Downed : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UBharatGE_Downed();
};

/** Treatment: instant override of Health (Bharat.Data.Health) and BloodVolume (Bharat.Data.Blood). */
UCLASS()
class BHARAT_API UBharatGE_Treatment : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UBharatGE_Treatment();
};

UCLASS(ClassGroup = (Bharat), meta = (BlueprintSpawnableComponent))
class BHARAT_API UBharatAbilitySystemComponent : public UAbilitySystemComponent
{
	GENERATED_BODY()

public:
	UBharatAbilitySystemComponent();

	/**
	 * Server: applies a Bharat effect to self with SetByCaller values and extra granted tags. Returns the active handle
	 * (invalid for instant effects or when not authoritative).
	 */
	FActiveGameplayEffectHandle ApplyBharatEffect(TSubclassOf<UGameplayEffect> EffectClass, const TMap<FGameplayTag, float>& SetByCaller, const FGameplayTagContainer& GrantedTags = FGameplayTagContainer());

	/** Server: removes an active effect if the handle is valid. */
	void RemoveBharatEffect(FActiveGameplayEffectHandle& Handle);

	UFUNCTION(BlueprintPure, Category = "Bharat|Abilities")
	bool HasBharatTag(FGameplayTag Tag) const { return HasMatchingGameplayTag(Tag); }
};
