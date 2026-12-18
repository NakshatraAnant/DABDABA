// Copyright [Working title]. All rights reserved.

#include "Character/BharatHealthAttributeSet.h"

#include "GameplayEffectExtension.h"
#include "Net/UnrealNetwork.h"

UBharatHealthAttributeSet::UBharatHealthAttributeSet()
{
	// The injury component overwrites MaxHealth from injuries.json max_health (= weapons.json health_max) at start-up.
	InitMaxHealth(100.f);
	InitHealth(100.f);
	InitArmour(0.f);
	InitBloodVolume(100.f);
	InitIncomingDamage(0.f);
}

void UBharatHealthAttributeSet::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION_NOTIFY(UBharatHealthAttributeSet, Health, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UBharatHealthAttributeSet, MaxHealth, COND_None, REPNOTIFY_Always);
	// Armour and blood are private body facts: only the owner's HUD shows them.
	DOREPLIFETIME_CONDITION_NOTIFY(UBharatHealthAttributeSet, Armour, COND_OwnerOnly, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UBharatHealthAttributeSet, BloodVolume, COND_OwnerOnly, REPNOTIFY_Always);
}

void UBharatHealthAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
{
	Super::PreAttributeChange(Attribute, NewValue);
	if (Attribute == GetHealthAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, GetMaxHealth());
	}
	else if (Attribute == GetMaxHealthAttribute())
	{
		NewValue = FMath::Max(NewValue, 1.f);
	}
	else if (Attribute == GetArmourAttribute() || Attribute == GetBloodVolumeAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, 100.f);
	}
}

void UBharatHealthAttributeSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data)
{
	Super::PostGameplayEffectExecute(Data);
	if (Data.EvaluatedData.Attribute == GetIncomingDamageAttribute())
	{
		const float Damage = FMath::Max(GetIncomingDamage(), 0.f);
		SetIncomingDamage(0.f);
		if (Damage > 0.f)
		{
			SetHealth(FMath::Clamp(GetHealth() - Damage, 0.f, GetMaxHealth()));
		}
	}
	else if (Data.EvaluatedData.Attribute == GetHealthAttribute())
	{
		// Periodic effects (bleeding) and treatment write Health directly; keep it in range.
		SetHealth(FMath::Clamp(GetHealth(), 0.f, GetMaxHealth()));
	}
	else if (Data.EvaluatedData.Attribute == GetBloodVolumeAttribute())
	{
		SetBloodVolume(FMath::Clamp(GetBloodVolume(), 0.f, 100.f));
	}
	else if (Data.EvaluatedData.Attribute == GetArmourAttribute())
	{
		SetArmour(FMath::Clamp(GetArmour(), 0.f, 100.f));
	}
}

void UBharatHealthAttributeSet::OnRep_Health(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UBharatHealthAttributeSet, Health, OldValue);
}

void UBharatHealthAttributeSet::OnRep_MaxHealth(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UBharatHealthAttributeSet, MaxHealth, OldValue);
}

void UBharatHealthAttributeSet::OnRep_Armour(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UBharatHealthAttributeSet, Armour, OldValue);
}

void UBharatHealthAttributeSet::OnRep_BloodVolume(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UBharatHealthAttributeSet, BloodVolume, OldValue);
}
