// Copyright Dabdaba project. All rights reserved.

#include "Character/DabdabaNeedsComponent.h"

#include "Backend/DabdabaBackendJson.h"
#include "Backend/DabdabaServerBackendSubsystem.h"
#include "Character/DabdabaCharacter.h"
#include "Character/DabdabaCharacterData.h"
#include "Character/DabdabaCharacterMovementComponent.h"
#include "Character/DabdabaInjuryComponent.h"
#include "Core/DabdabaContentSubsystem.h"
#include "Dom/JsonObject.h"
#include "Economy/DabdabaEconomyTypes.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Net/DabdabaPlayerState.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "World/DabdabaWeatherSubsystem.h"

namespace
{
	constexpr int32 NeedTotal = dabdaba::rules::NeedCount;
	constexpr float NeedsValueScale = 100.f;
	constexpr float NeedsTickSeconds = 1.f;

	const TCHAR* NeedId(int32 Index)
	{
		static const TCHAR* const Ids[NeedTotal] = {TEXT("hunger"), TEXT("thirst"), TEXT("energy"), TEXT("hygiene")};
		return Ids[Index];
	}
}

UDabdabaNeedsComponent::UDabdabaNeedsComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
	ReplicatedValues.Init(static_cast<uint16>(dabdaba::rules::NeedMax * NeedsValueScale), NeedTotal);
}

void UDabdabaNeedsComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(UDabdabaNeedsComponent, ReplicatedValues, COND_OwnerOnly);
	DOREPLIFETIME(UDabdabaNeedsComponent, bNpcReacts);
	DOREPLIFETIME(UDabdabaNeedsComponent, bSleeping);
}

void UDabdabaNeedsComponent::BeginPlay()
{
	Super::BeginPlay();
	EnsureConfig();
	RefreshEffects();
	if (HasAuthority())
	{
		GetWorld()->GetTimerManager().SetTimer(DrainTimer, this, &UDabdabaNeedsComponent::TickNeeds, NeedsTickSeconds, true);
	}
}

void UDabdabaNeedsComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DrainTimer);
	}
	Super::EndPlay(EndPlayReason);
}

void UDabdabaNeedsComponent::EnsureConfig()
{
	if (!bConfigLoaded)
	{
		const UDabdabaContentSubsystem* Content = DabdabaCharacterData::GetContent(this);
		Config = DabdabaCharacterData::BuildNeedsConfig(Content);
		HeatThresholdC = DabdabaCharacterData::GetHeatThresholdC(Content);
		bConfigLoaded = true;
	}
}

ADabdabaCharacter* UDabdabaNeedsComponent::GetDabdabaCharacter() const
{
	return Cast<ADabdabaCharacter>(GetOwner());
}

bool UDabdabaNeedsComponent::IsHot() const
{
	const UWorld* World = GetWorld();
	const UDabdabaWeatherSubsystem* Weather = World ? World->GetSubsystem<UDabdabaWeatherSubsystem>() : nullptr;
	return Weather && Weather->GetTemperatureC() >= HeatThresholdC;
}

void UDabdabaNeedsComponent::TickNeeds()
{
	const ADabdabaCharacter* Character = GetDabdabaCharacter();
	// A collapsed character is in the hands of the injury system; needs pause until they wake.
	if (!Character || !Character->IsDowned())
	{
		AdvanceNeeds(NeedsTickSeconds);
	}
}

void UDabdabaNeedsComponent::AdvanceNeeds(double DeltaSeconds)
{
	if (!HasAuthority() || DeltaSeconds <= 0.0)
	{
		return;
	}
	EnsureConfig();
	const ADabdabaCharacter* Character = GetDabdabaCharacter();
	const UDabdabaCharacterMovementComponent* Movement = Character ? Character->GetDabdabaMovement() : nullptr;

	dabdaba::rules::FNeedsContext Context;
	Context.bHot = IsHot();
	Context.bSleeping = bSleeping;
	Context.bExerting = Movement && Movement->IsSprinting();
	dabdaba::rules::DrainNeeds(State, Config, Context, DeltaSeconds);
	PublishState();

	if (bSleeping && State.Get(dabdaba::rules::ENeed::Energy) >= dabdaba::rules::NeedMax)
	{
		StopSleeping();
	}
	if (Effects.HealthLossPerSecond > 0.f && Character && Character->GetInjuries())
	{
		Character->GetInjuries()->ApplyHealthLoss(static_cast<float>(Effects.HealthLossPerSecond * DeltaSeconds));
	}
}

void UDabdabaNeedsComponent::PublishState()
{
	for (int32 Index = 0; Index < NeedTotal; ++Index)
	{
		const double Value = State.Values[static_cast<size_t>(Index)];
		ReplicatedValues[Index] = static_cast<uint16>(FMath::RoundToInt32(Value * NeedsValueScale));
	}
	RefreshEffects();
	bNpcReacts = Effects.bNpcReacts;
	OnNeedsChanged.Broadcast();
}

void UDabdabaNeedsComponent::RefreshEffects()
{
	const dabdaba::rules::FNeedsEffects Result = dabdaba::rules::ComputeNeedsEffects(State, Config);
	Effects.StaminaMaxMultiplier = static_cast<float>(Result.StaminaMaxMultiplier);
	Effects.StaminaRegenMultiplier = static_cast<float>(Result.StaminaRegenMultiplier);
	Effects.EdgeBlur = static_cast<float>(Result.EdgeBlur);
	Effects.ReactionDelaySeconds = static_cast<float>(Result.ReactionDelaySeconds);
	Effects.DrivingBlur = static_cast<float>(Result.DrivingBlur);
	Effects.bNpcReacts = Result.bNpcReacts;
	Effects.bJobRefusal = Result.bJobRefusal;
	Effects.HealthLossPerSecond = static_cast<float>(Result.HealthLossPerSecond);
}

void UDabdabaNeedsComponent::OnRep_Values()
{
	EnsureConfig();
	for (int32 Index = 0; Index < NeedTotal && Index < ReplicatedValues.Num(); ++Index)
	{
		State.Set(static_cast<dabdaba::rules::ENeed>(Index), ReplicatedValues[Index] / NeedsValueScale);
	}
	RefreshEffects();
	OnNeedsChanged.Broadcast();
}

float UDabdabaNeedsComponent::GetNeed(EDabdabaNeed Need) const
{
	return static_cast<float>(State.Get(static_cast<dabdaba::rules::ENeed>(Need)));
}

void UDabdabaNeedsComponent::SetNeed(EDabdabaNeed Need, float Value)
{
	if (HasAuthority() && FMath::IsFinite(Value))
	{
		EnsureConfig();
		State.Set(static_cast<dabdaba::rules::ENeed>(Need), Value);
		PublishState();
	}
}

void UDabdabaNeedsComponent::AddToNeeds(float Hunger, float Thirst, float Energy, float Hygiene)
{
	if (!HasAuthority() || !FMath::IsFinite(Hunger + Thirst + Energy + Hygiene))
	{
		return;
	}
	EnsureConfig();
	dabdaba::rules::FConsumableEffects Points;
	Points.Points = {Hunger, Thirst, Energy, Hygiene};
	dabdaba::rules::ApplyConsumable(State, Points);
	PublishState();
}

bool UDabdabaNeedsComponent::ApplyItemEffects(FName ItemId)
{
	const UDabdabaContentSubsystem* Content = DabdabaCharacterData::GetContent(this);
	const FDabdabaPriceRow* Row = Content ? Content->FindRow<FDabdabaPriceRow>(TEXT("Prices"), ItemId) : nullptr;
	if (!Row || !HasAuthority())
	{
		return false;
	}
	AddToNeeds(static_cast<float>(Row->EffectsHunger), static_cast<float>(Row->EffectsThirst), static_cast<float>(Row->EffectsEnergy), static_cast<float>(Row->EffectsHygiene));
	return true;
}

void UDabdabaNeedsComponent::StartSleeping()
{
	const ADabdabaCharacter* Character = GetDabdabaCharacter();
	if (HasAuthority() && Character && !Character->IsDowned() && !Character->GetCurrentVehicle())
	{
		bSleeping = true;
		OnNeedsChanged.Broadcast();
	}
}

void UDabdabaNeedsComponent::StopSleeping()
{
	if (HasAuthority() && bSleeping)
	{
		bSleeping = false;
		OnNeedsChanged.Broadcast();
	}
}

void UDabdabaNeedsComponent::ServerWakeUp_Implementation()
{
	StopSleeping();
}

void UDabdabaNeedsComponent::ServerConsumeItem_Implementation(FName ItemId)
{
	const ADabdabaCharacter* Character = GetDabdabaCharacter();
	const ADabdabaPlayerState* PlayerState = Character ? Character->GetDabdabaPlayerState() : nullptr;
	const UDabdabaContentSubsystem* Content = DabdabaCharacterData::GetContent(this);
	const FDabdabaPriceRow* Row = Content && !ItemId.IsNone() ? Content->FindRow<FDabdabaPriceRow>(TEXT("Prices"), ItemId) : nullptr;
	const bool bHasEffect = Row && (Row->EffectsHunger != 0 || Row->EffectsThirst != 0 || Row->EffectsEnergy != 0 || Row->EffectsHygiene != 0);
	UDabdabaServerBackendSubsystem* Backend = GetWorld()->GetGameInstance() ? GetWorld()->GetGameInstance()->GetSubsystem<UDabdabaServerBackendSubsystem>() : nullptr;

	// One item at a time: the next bite starts when Nakama has confirmed the last one.
	if (!PlayerState || !Backend || !bHasEffect || bConsuming || Character->IsDowned())
	{
		ClientItemConsumed(ItemId, false);
		return;
	}
	bConsuming = true;
	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("character_id"), PlayerState->GetCharacterId());
	Payload->SetStringField(TEXT("item_id"), ItemId.ToString());
	Payload->SetNumberField(TEXT("quantity"), 1);
	TWeakObjectPtr<UDabdabaNeedsComponent> WeakThis(this);
	Backend->CallServerRpc(TEXT("srv_item_consume"), Payload, FDabdabaRpcComplete::CreateLambda([WeakThis, ItemId](const FDabdabaRpcResult& Result)
	{
		if (UDabdabaNeedsComponent* Self = WeakThis.Get())
		{
			Self->bConsuming = false;
			Self->ClientItemConsumed(ItemId, Result.bOk && Self->ApplyItemEffects(ItemId));
		}
	}));
}

void UDabdabaNeedsComponent::ClientItemConsumed_Implementation(FName ItemId, bool bSuccess)
{
	OnItemConsumed.Broadcast(ItemId, bSuccess);
}

TSharedRef<FJsonObject> UDabdabaNeedsComponent::SaveState() const
{
	const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
	for (int32 Index = 0; Index < NeedTotal; ++Index)
	{
		Out->SetNumberField(NeedId(Index), State.Values[static_cast<size_t>(Index)]);
	}
	return Out;
}

void UDabdabaNeedsComponent::LoadState(const FJsonObject& Saved)
{
	if (!HasAuthority())
	{
		return;
	}
	EnsureConfig();
	for (int32 Index = 0; Index < NeedTotal; ++Index)
	{
		State.Set(static_cast<dabdaba::rules::ENeed>(Index), DabdabaBackendJson::GetNumber(Saved, NeedId(Index), dabdaba::rules::NeedMax));
	}
	PublishState();
}
