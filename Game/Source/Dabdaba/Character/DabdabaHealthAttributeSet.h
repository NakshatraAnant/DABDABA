// Copyright DABDABA. All rights reserved.
//
// Health, armour and blood (PLAN M3.3, D-027). Health never regenerates on its own (Game design: "no regenerating
// health"); only treatment effects raise it. IncomingDamage is a meta attribute so every source of damage goes
// through one clamp and one collapse check on the server.

#pragma once

#include "AbilitySystemComponent.h"
#include "AttributeSet.h"
#include "CoreMinimal.h"

#include "DabdabaHealthAttributeSet.generated.h"

#define DABDABA_ATTRIBUTE_ACCESSORS(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_PROPERTY_GETTER(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_GETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_SETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_INITTER(PropertyName)

UCLASS()
class DABDABA_API UDabdabaHealthAttributeSet : public UAttributeSet
{
	GENERATED_BODY()

public:
	UDabdabaHealthAttributeSet();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
	virtual void PostGameplayEffectExecute(const struct FGameplayEffectModCallbackData& Data) override;

	/** 0..MaxHealth. Collapse at the injuries.json downed_health threshold. */
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Health, Category = "Dabdaba|Health")
	FGameplayAttributeData Health;
	DABDABA_ATTRIBUTE_ACCESSORS(UDabdabaHealthAttributeSet, Health)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MaxHealth, Category = "Dabdaba|Health")
	FGameplayAttributeData MaxHealth;
	DABDABA_ATTRIBUTE_ACCESSORS(UDabdabaHealthAttributeSet, MaxHealth)

	/** Armour vest durability 0..100 (weapons.json armour.durability); Combat wears it down per hit. */
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Armour, Category = "Dabdaba|Health")
	FGameplayAttributeData Armour;
	DABDABA_ATTRIBUTE_ACCESSORS(UDabdabaHealthAttributeSet, Armour)

	/** Blood volume percent 0..100; bleeding lowers it and the hospital restores it. */
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_BloodVolume, Category = "Dabdaba|Health")
	FGameplayAttributeData BloodVolume;
	DABDABA_ATTRIBUTE_ACCESSORS(UDabdabaHealthAttributeSet, BloodVolume)

	/** Meta attribute (server only, not replicated): damage waiting to be applied to Health. */
	UPROPERTY(BlueprintReadOnly, Category = "Dabdaba|Health")
	FGameplayAttributeData IncomingDamage;
	DABDABA_ATTRIBUTE_ACCESSORS(UDabdabaHealthAttributeSet, IncomingDamage)

protected:
	UFUNCTION()
	void OnRep_Health(const FGameplayAttributeData& OldValue);
	UFUNCTION()
	void OnRep_MaxHealth(const FGameplayAttributeData& OldValue);
	UFUNCTION()
	void OnRep_Armour(const FGameplayAttributeData& OldValue);
	UFUNCTION()
	void OnRep_BloodVolume(const FGameplayAttributeData& OldValue);
};
