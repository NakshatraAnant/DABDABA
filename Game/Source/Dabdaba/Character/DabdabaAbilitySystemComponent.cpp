// Copyright DABDABA. All rights reserved.

#include "Character/DabdabaAbilitySystemComponent.h"

#include "Character/DabdabaCharacterTags.h"
#include "Character/DabdabaCharacterTypes.h"
#include "Character/DabdabaHealthAttributeSet.h"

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

UDabdabaGE_Damage::UDabdabaGE_Damage()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;
	Modifiers.Add(SetByCallerModifier(UDabdabaHealthAttributeSet::GetIncomingDamageAttribute(), EGameplayModOp::Additive, DabdabaTags::Data_Damage));
}

UDabdabaGE_Bleeding::UDabdabaGE_Bleeding()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	Period = FScalableFloat(PeriodSeconds);
	bExecutePeriodicEffectOnApplication = false;
	// Magnitudes are negative SetByCaller values: each period subtracts health and blood.
	Modifiers.Add(SetByCallerModifier(UDabdabaHealthAttributeSet::GetHealthAttribute(), EGameplayModOp::Additive, DabdabaTags::Data_HealthPerPeriod));
	Modifiers.Add(SetByCallerModifier(UDabdabaHealthAttributeSet::GetBloodVolumeAttribute(), EGameplayModOp::Additive, DabdabaTags::Data_BloodPerPeriod));
}

UDabdabaGE_Fracture::UDabdabaGE_Fracture()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
}

UDabdabaGE_HeadInjury::UDabdabaGE_HeadInjury()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
}

UDabdabaGE_Downed::UDabdabaGE_Downed()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
}

UDabdabaGE_Treatment::UDabdabaGE_Treatment()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;
	Modifiers.Add(SetByCallerModifier(UDabdabaHealthAttributeSet::GetHealthAttribute(), EGameplayModOp::Override, DabdabaTags::Data_Health));
	Modifiers.Add(SetByCallerModifier(UDabdabaHealthAttributeSet::GetBloodVolumeAttribute(), EGameplayModOp::Override, DabdabaTags::Data_Blood));
}

UDabdabaAbilitySystemComponent::UDabdabaAbilitySystemComponent()
{
	SetIsReplicatedByDefault(true);
	// Mixed: the owner gets full effect replication (HUD), other players only tags and cues (cheap at 100 players).
	ReplicationMode = EGameplayEffectReplicationMode::Mixed;
}

FActiveGameplayEffectHandle UDabdabaAbilitySystemComponent::ApplyDabdabaEffect(TSubclassOf<UGameplayEffect> EffectClass, const TMap<FGameplayTag, float>& SetByCaller, const FGameplayTagContainer& GrantedTags)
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

void UDabdabaAbilitySystemComponent::RemoveDabdabaEffect(FActiveGameplayEffectHandle& Handle)
{
	if (Handle.IsValid() && IsOwnerActorAuthoritative())
	{
		RemoveActiveGameplayEffect(Handle);
	}
	Handle.Invalidate();
}
