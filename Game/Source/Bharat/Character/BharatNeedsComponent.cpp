// Copyright Bharat project. All rights reserved.

#include "Character/BharatNeedsComponent.h"

#include "Backend/BharatBackendJson.h"
#include "Backend/BharatServerBackendSubsystem.h"
#include "Character/BharatCharacter.h"
#include "Character/BharatCharacterData.h"
#include "Character/BharatCharacterMovementComponent.h"
#include "Character/BharatInjuryComponent.h"
#include "Core/BharatContentSubsystem.h"
#include "Dom/JsonObject.h"
#include "Economy/BharatEconomyTypes.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Net/BharatPlayerState.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "World/BharatWeatherSubsystem.h"

namespace
{
	constexpr int32 NeedTotal = bharat::rules::NeedCount;
	constexpr float NeedsValueScale = 100.f;
	constexpr float NeedsTickSeconds = 1.f;

	const TCHAR* NeedId(int32 Index)
	{
		static const TCHAR* const Ids[NeedTotal] = {TEXT("hunger"), TEXT("thirst"), TEXT("energy"), TEXT("hygiene")};
		return Ids[Index];
	}
}

UBharatNeedsComponent::UBharatNeedsComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
	ReplicatedValues.Init(static_cast<uint16>(bharat::rules::NeedMax * NeedsValueScale), NeedTotal);
}

void UBharatNeedsComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(UBharatNeedsComponent, ReplicatedValues, COND_OwnerOnly);
	DOREPLIFETIME(UBharatNeedsComponent, bNpcReacts);
	DOREPLIFETIME(UBharatNeedsComponent, bSleeping);
}

void UBharatNeedsComponent::BeginPlay()
{
	Super::BeginPlay();
	EnsureConfig();
	RefreshEffects();
	if (HasAuthority())
	{
		GetWorld()->GetTimerManager().SetTimer(DrainTimer, this, &UBharatNeedsComponent::TickNeeds, NeedsTickSeconds, true);
	}
}

void UBharatNeedsComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DrainTimer);
	}
	Super::EndPlay(EndPlayReason);
}

void UBharatNeedsComponent::EnsureConfig()
{
	if (!bConfigLoaded)
	{
		const UBharatContentSubsystem* Content = BharatCharacterData::GetContent(this);
		Config = BharatCharacterData::BuildNeedsConfig(Content);
		HeatThresholdC = BharatCharacterData::GetHeatThresholdC(Content);
		bConfigLoaded = true;
	}
}

ABharatCharacter* UBharatNeedsComponent::GetBharatCharacter() const
{
	return Cast<ABharatCharacter>(GetOwner());
}

bool UBharatNeedsComponent::IsHot() const
{
	const UWorld* World = GetWorld();
	const UBharatWeatherSubsystem* Weather = World ? World->GetSubsystem<UBharatWeatherSubsystem>() : nullptr;
	return Weather && Weather->GetTemperatureC() >= HeatThresholdC;
}

void UBharatNeedsComponent::TickNeeds()
{
	const ABharatCharacter* Character = GetBharatCharacter();
	// A collapsed character is in the hands of the injury system; needs pause until they wake.
	if (!Character || !Character->IsDowned())
	{
		AdvanceNeeds(NeedsTickSeconds);
	}
}

void UBharatNeedsComponent::AdvanceNeeds(double DeltaSeconds)
{
	if (!HasAuthority() || DeltaSeconds <= 0.0)
	{
		return;
	}
	EnsureConfig();
	const ABharatCharacter* Character = GetBharatCharacter();
	const UBharatCharacterMovementComponent* Movement = Character ? Character->GetBharatMovement() : nullptr;

	bharat::rules::FNeedsContext Context;
	Context.bHot = IsHot();
	Context.bSleeping = bSleeping;
	Context.bExerting = Movement && Movement->IsSprinting();
	bharat::rules::DrainNeeds(State, Config, Context, DeltaSeconds);
	PublishState();

	if (bSleeping && State.Get(bharat::rules::ENeed::Energy) >= bharat::rules::NeedMax)
	{
		StopSleeping();
	}
	if (Effects.HealthLossPerSecond > 0.f && Character && Character->GetInjuries())
	{
		Character->GetInjuries()->ApplyHealthLoss(static_cast<float>(Effects.HealthLossPerSecond * DeltaSeconds));
	}
}

void UBharatNeedsComponent::PublishState()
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

void UBharatNeedsComponent::RefreshEffects()
{
	const bharat::rules::FNeedsEffects Result = bharat::rules::ComputeNeedsEffects(State, Config);
	Effects.StaminaMaxMultiplier = static_cast<float>(Result.StaminaMaxMultiplier);
	Effects.StaminaRegenMultiplier = static_cast<float>(Result.StaminaRegenMultiplier);
	Effects.EdgeBlur = static_cast<float>(Result.EdgeBlur);
	Effects.ReactionDelaySeconds = static_cast<float>(Result.ReactionDelaySeconds);
	Effects.DrivingBlur = static_cast<float>(Result.DrivingBlur);
	Effects.bNpcReacts = Result.bNpcReacts;
	Effects.bJobRefusal = Result.bJobRefusal;
	Effects.HealthLossPerSecond = static_cast<float>(Result.HealthLossPerSecond);
}

void UBharatNeedsComponent::OnRep_Values()
{
	EnsureConfig();
	for (int32 Index = 0; Index < NeedTotal && Index < ReplicatedValues.Num(); ++Index)
	{
		State.Set(static_cast<bharat::rules::ENeed>(Index), ReplicatedValues[Index] / NeedsValueScale);
	}
	RefreshEffects();
	OnNeedsChanged.Broadcast();
}

float UBharatNeedsComponent::GetNeed(EBharatNeed Need) const
{
	return static_cast<float>(State.Get(static_cast<bharat::rules::ENeed>(Need)));
}

void UBharatNeedsComponent::SetNeed(EBharatNeed Need, float Value)
{
	if (HasAuthority() && FMath::IsFinite(Value))
	{
		EnsureConfig();
		State.Set(static_cast<bharat::rules::ENeed>(Need), Value);
		PublishState();
	}
}

void UBharatNeedsComponent::AddToNeeds(float Hunger, float Thirst, float Energy, float Hygiene)
{
	if (!HasAuthority() || !FMath::IsFinite(Hunger + Thirst + Energy + Hygiene))
	{
		return;
	}
	EnsureConfig();
	bharat::rules::FConsumableEffects Points;
	Points.Points = {Hunger, Thirst, Energy, Hygiene};
	bharat::rules::ApplyConsumable(State, Points);
	PublishState();
}

bool UBharatNeedsComponent::ApplyItemEffects(FName ItemId)
{
	const UBharatContentSubsystem* Content = BharatCharacterData::GetContent(this);
	const FBharatPriceRow* Row = Content ? Content->FindRow<FBharatPriceRow>(TEXT("Prices"), ItemId) : nullptr;
	if (!Row || !HasAuthority())
	{
		return false;
	}
	AddToNeeds(static_cast<float>(Row->EffectsHunger), static_cast<float>(Row->EffectsThirst), static_cast<float>(Row->EffectsEnergy), static_cast<float>(Row->EffectsHygiene));
	return true;
}

void UBharatNeedsComponent::StartSleeping()
{
	const ABharatCharacter* Character = GetBharatCharacter();
	if (HasAuthority() && Character && !Character->IsDowned() && !Character->GetCurrentVehicle())
	{
		bSleeping = true;
		OnNeedsChanged.Broadcast();
	}
}

void UBharatNeedsComponent::StopSleeping()
{
	if (HasAuthority() && bSleeping)
	{
		bSleeping = false;
		OnNeedsChanged.Broadcast();
	}
}

void UBharatNeedsComponent::ServerWakeUp_Implementation()
{
	StopSleeping();
}

void UBharatNeedsComponent::ServerConsumeItem_Implementation(FName ItemId)
{
	const ABharatCharacter* Character = GetBharatCharacter();
	const ABharatPlayerState* PlayerState = Character ? Character->GetBharatPlayerState() : nullptr;
	const UBharatContentSubsystem* Content = BharatCharacterData::GetContent(this);
	const FBharatPriceRow* Row = Content && !ItemId.IsNone() ? Content->FindRow<FBharatPriceRow>(TEXT("Prices"), ItemId) : nullptr;
	const bool bHasEffect = Row && (Row->EffectsHunger != 0 || Row->EffectsThirst != 0 || Row->EffectsEnergy != 0 || Row->EffectsHygiene != 0);
	UBharatServerBackendSubsystem* Backend = GetWorld()->GetGameInstance() ? GetWorld()->GetGameInstance()->GetSubsystem<UBharatServerBackendSubsystem>() : nullptr;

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
	TWeakObjectPtr<UBharatNeedsComponent> WeakThis(this);
	Backend->CallServerRpc(TEXT("srv_item_consume"), Payload, FBharatRpcComplete::CreateLambda([WeakThis, ItemId](const FBharatRpcResult& Result)
	{
		if (UBharatNeedsComponent* Self = WeakThis.Get())
		{
			Self->bConsuming = false;
			Self->ClientItemConsumed(ItemId, Result.bOk && Self->ApplyItemEffects(ItemId));
		}
	}));
}

void UBharatNeedsComponent::ClientItemConsumed_Implementation(FName ItemId, bool bSuccess)
{
	OnItemConsumed.Broadcast(ItemId, bSuccess);
}

TSharedRef<FJsonObject> UBharatNeedsComponent::SaveState() const
{
	const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
	for (int32 Index = 0; Index < NeedTotal; ++Index)
	{
		Out->SetNumberField(NeedId(Index), State.Values[static_cast<size_t>(Index)]);
	}
	return Out;
}

void UBharatNeedsComponent::LoadState(const FJsonObject& Saved)
{
	if (!HasAuthority())
	{
		return;
	}
	EnsureConfig();
	for (int32 Index = 0; Index < NeedTotal; ++Index)
	{
		State.Set(static_cast<bharat::rules::ENeed>(Index), BharatBackendJson::GetNumber(Saved, NeedId(Index), bharat::rules::NeedMax));
	}
	PublishState();
}
