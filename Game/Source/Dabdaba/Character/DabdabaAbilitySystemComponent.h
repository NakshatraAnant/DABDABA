// Copyright DABDABA. All rights reserved.
//
// Ability system of the character (GAS is a fixed choice: CLAUDE.md). Adds the C++ gameplay effects of the body and
// small helpers to apply them with SetByCaller magnitudes and granted tags.

#pragma once

#include "AbilitySystemComponent.h"
#include "CoreMinimal.h"
#include "GameplayEffect.h"

#include "DabdabaAbilitySystemComponent.generated.h"

/** Instant: SetByCaller Dabdaba.Data.Damage into IncomingDamage. */
UCLASS()
class DABDABA_API UDabdabaGE_Damage : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UDabdabaGE_Damage();
};

/**
 * Bleeding wound: infinite, every second takes SetByCaller Dabdaba.Data.HealthPerPeriod from Health and
 * Dabdaba.Data.BloodPerPeriod from BloodVolume, until a first-aid kit or the hospital removes it.
 */
UCLASS()
class DABDABA_API UDabdabaGE_Bleeding : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UDabdabaGE_Bleeding();

	static constexpr float PeriodSeconds = 1.f;
};

/** Broken bone: infinite, grants Injury.Fracture.Arm or .Leg (added to the spec) until hospital treatment. */
UCLASS()
class DABDABA_API UDabdabaGE_Fracture : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UDabdabaGE_Fracture();
};

/** Head injury: infinite, grants Injury.Head; the HUD blurs vision while the tag is present. */
UCLASS()
class DABDABA_API UDabdabaGE_HeadInjury : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UDabdabaGE_HeadInjury();
};

/** Collapsed: infinite, grants State.Downed until revived or treated. */
UCLASS()
class DABDABA_API UDabdabaGE_Downed : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UDabdabaGE_Downed();
};

/** Treatment: instant override of Health (Dabdaba.Data.Health) and BloodVolume (Dabdaba.Data.Blood). */
UCLASS()
class DABDABA_API UDabdabaGE_Treatment : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UDabdabaGE_Treatment();
};

UCLASS(ClassGroup = (Dabdaba), meta = (BlueprintSpawnableComponent))
class DABDABA_API UDabdabaAbilitySystemComponent : public UAbilitySystemComponent
{
	GENERATED_BODY()

public:
	UDabdabaAbilitySystemComponent();

	/**
	 * Server: applies a Dabdaba effect to self with SetByCaller values and extra granted tags. Returns the active handle
	 * (invalid for instant effects or when not authoritative).
	 */
	FActiveGameplayEffectHandle ApplyDabdabaEffect(TSubclassOf<UGameplayEffect> EffectClass, const TMap<FGameplayTag, float>& SetByCaller, const FGameplayTagContainer& GrantedTags = FGameplayTagContainer());

	/** Server: removes an active effect if the handle is valid. */
	void RemoveDabdabaEffect(FActiveGameplayEffectHandle& Handle);

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Abilities")
	bool HasDabdabaTag(FGameplayTag Tag) const { return HasMatchingGameplayTag(Tag); }
};
