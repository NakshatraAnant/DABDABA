// Copyright [Working title]. All rights reserved.

#include "Character/BharatAbilitySystemComponent.h"

#include "Character/BharatCharacterTags.h"
#include "Character/BharatCharacterTypes.h"
#include "Character/BharatHealthAttributeSet.h"

namespace
{
	FGameplayModifierInfo SetByCallerModifier(const FGameplayAttribute& Attribute, TEnumAsByte<EGameplayModOp::Type> Op, const FGameplayTag& DataTag)
	{
		FSetByCallerFloat SetByCaller;
		SetByCaller.DataTag = DataTag;
		FGameplayModifierInfo Modifier;
		Modifier.Attribute = Attribute;
		Modifier.ModifierOp = Op;
		Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(SetByCaller);
		return Modifier;
	}
}

UBharatGE_Damage::UBharatGE_Damage()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;
	Modifiers.Add(SetByCallerModifier(UBharatHealthAttributeSet::GetIncomingDamageAttribute(), EGameplayModOp::Additive, BharatTags::Data_Damage));
}

UBharatGE_Bleeding::UBharatGE_Bleeding()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	Period = FScalableFloat(PeriodSeconds);
	bExecutePeriodicEffectOnApplication = false;
	// Magnitudes are negative SetByCaller values: each period subtracts health and blood.
	Modifiers.Add(SetByCallerModifier(UBharatHealthAttributeSet::GetHealthAttribute(), EGameplayModOp::Additive, BharatTags::Data_HealthPerPeriod));
	Modifiers.Add(SetByCallerModifier(UBharatHealthAttributeSet::GetBloodVolumeAttribute(), EGameplayModOp::Additive, BharatTags::Data_BloodPerPeriod));
}

UBharatGE_Fracture::UBharatGE_Fracture()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
}

UBharatGE_HeadInjury::UBharatGE_HeadInjury()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
}

UBharatGE_Downed::UBharatGE_Downed()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
}

UBharatGE_Treatment::UBharatGE_Treatment()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;
	Modifiers.Add(SetByCallerModifier(UBharatHealthAttributeSet::GetHealthAttribute(), EGameplayModOp::Override, BharatTags::Data_Health));
	Modifiers.Add(SetByCallerModifier(UBharatHealthAttributeSet::GetBloodVolumeAttribute(), EGameplayModOp::Override, BharatTags::Data_Blood));
}

UBharatAbilitySystemComponent::UBharatAbilitySystemComponent()
{
	SetIsReplicatedByDefault(true);
	// Mixed: the owner gets full effect replication (HUD), other players only tags and cues (cheap at 100 players).
	ReplicationMode = EGameplayEffectReplicationMode::Mixed;
}

FActiveGameplayEffectHandle UBharatAbilitySystemComponent::ApplyBharatEffect(TSubclassOf<UGameplayEffect> EffectClass, const TMap<FGameplayTag, float>& SetByCaller, const FGameplayTagContainer& GrantedTags)
{
	if (!EffectClass || !IsOwnerActorAuthoritative())
	{
		return FActiveGameplayEffectHandle();
	}
	const FGameplayEffectSpecHandle Spec = MakeOutgoingSpec(EffectClass, 1.f, MakeEffectContext());
	if (!Spec.IsValid())
	{
		return FActiveGameplayEffectHandle();
	}
	for (const TPair<FGameplayTag, float>& Pair : SetByCaller)
	{
		Spec.Data->SetSetByCallerMagnitude(Pair.Key, Pair.Value);
	}
	// Granted tags travel with the spec so one fracture class serves arms and legs.
	Spec.Data->DynamicGrantedTags.AppendTags(GrantedTags);
	return ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
}

void UBharatAbilitySystemComponent::RemoveBharatEffect(FActiveGameplayEffectHandle& Handle)
{
	if (Handle.IsValid() && IsOwnerActorAuthoritative())
	{
		RemoveActiveGameplayEffect(Handle);
	}
	Handle.Invalidate();
}
