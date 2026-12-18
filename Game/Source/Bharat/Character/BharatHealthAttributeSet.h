// Copyright [Working title]. All rights reserved.
//
// Health, armour and blood (PLAN M3.3, D-027). Health never regenerates on its own (Game design: "no regenerating
// health"); only treatment effects raise it. IncomingDamage is a meta attribute so every source of damage goes
// through one clamp and one collapse check on the server.

#pragma once

#include "AbilitySystemComponent.h"
#include "AttributeSet.h"
#include "CoreMinimal.h"

#include "BharatHealthAttributeSet.generated.h"

#define BHARAT_ATTRIBUTE_ACCESSORS(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_PROPERTY_GETTER(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_GETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_SETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_INITTER(PropertyName)

UCLASS()
class BHARAT_API UBharatHealthAttributeSet : public UAttributeSet
{
	GENERATED_BODY()

public:
	UBharatHealthAttributeSet();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
	virtual void PostGameplayEffectExecute(const struct FGameplayEffectModCallbackData& Data) override;

	/** 0..MaxHealth. Collapse at the injuries.json downed_health threshold. */
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Health, Category = "Bharat|Health")
	FGameplayAttributeData Health;
	BHARAT_ATTRIBUTE_ACCESSORS(UBharatHealthAttributeSet, Health)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MaxHealth, Category = "Bharat|Health")
	FGameplayAttributeData MaxHealth;
	BHARAT_ATTRIBUTE_ACCESSORS(UBharatHealthAttributeSet, MaxHealth)

	/** Armour vest durability 0..100 (weapons.json armour.durability); Combat wears it down per hit. */
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Armour, Category = "Bharat|Health")
	FGameplayAttributeData Armour;
	BHARAT_ATTRIBUTE_ACCESSORS(UBharatHealthAttributeSet, Armour)

	/** Blood volume percent 0..100; bleeding lowers it and the hospital restores it. */
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_BloodVolume, Category = "Bharat|Health")
	FGameplayAttributeData BloodVolume;
	BHARAT_ATTRIBUTE_ACCESSORS(UBharatHealthAttributeSet, BloodVolume)

	/** Meta attribute (server only, not replicated): damage waiting to be applied to Health. */
	UPROPERTY(BlueprintReadOnly, Category = "Bharat|Health")
	FGameplayAttributeData IncomingDamage;
	BHARAT_ATTRIBUTE_ACCESSORS(UBharatHealthAttributeSet, IncomingDamage)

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
