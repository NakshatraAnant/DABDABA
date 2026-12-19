// Copyright Dabdaba project. All rights reserved.

#include "Net/DabdabaPlayerState.h"

#include "Character/DabdabaCharacterData.h"
#include "Character/DabdabaProgressionComponent.h"
#include "Components/GameFrameworkComponentManager.h"
#include "Core/DabdabaContentSubsystem.h"
#include "Core/DabdabaTimeSubsystem.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "DabdabaPlayerState"

ADabdabaPlayerState::ADabdabaPlayerState()
{
	Progression = CreateDefaultSubobject<UDabdabaProgressionComponent>(TEXT("Progression"));
	SetNetUpdateFrequency(10.f);
}

void ADabdabaPlayerState::PreInitializeComponents()
{
	Super::PreInitializeComponents();
	UGameFrameworkComponentManager::AddGameFrameworkComponentReceiver(this);
}

void ADabdabaPlayerState::BeginPlay()
{
	UGameFrameworkComponentManager::SendGameFrameworkComponentExtensionEvent(this, UGameFrameworkComponentManager::NAME_GameActorReady);
	Super::BeginPlay();
	if (HasAuthority())
	{
		GetWorldTimerManager().SetTimer(ProtectionTimer, this, &ADabdabaPlayerState::RefreshProtection, 10.f, true);
	}
}

void ADabdabaPlayerState::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(ProtectionTimer);
	UGameFrameworkComponentManager::RemoveGameFrameworkComponentReceiver(this);
	Super::EndPlay(EndPlayReason);
}

void ADabdabaPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ADabdabaPlayerState, Profile, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ADabdabaPlayerState, Wardrobe, COND_OwnerOnly);
	DOREPLIFETIME(ADabdabaPlayerState, PublicCharacterId);
	DOREPLIFETIME(ADabdabaPlayerState, PublicUserId);
	DOREPLIFETIME(ADabdabaPlayerState, PublicName);
	DOREPLIFETIME(ADabdabaPlayerState, PublicFaction);
	DOREPLIFETIME(ADabdabaPlayerState, bNewInTown);
	DOREPLIFETIME(ADabdabaPlayerState, bInPrologue);
}

void ADabdabaPlayerState::SetProfile(const FDabdabaPlayerProfile& NewProfile)
{
	if (!HasAuthority())
	{
		return;
	}
	Profile = NewProfile;
	PublicCharacterId = Profile.CharacterId;
	PublicUserId = Profile.UserId;
	PublicName = Profile.CharacterName;
	PublicFaction = Profile.Faction;
	SetPlayerName(PublicName);
	RefreshProtection();
	OnProfileChanged.Broadcast();
}

void ADabdabaPlayerState::RefreshProtection()
{
	const UWorld* World = GetWorld();
	const UDabdabaTimeSubsystem* Time = World ? World->GetSubsystem<UDabdabaTimeSubsystem>() : nullptr;
	const int64 Now = Time ? Time->GetServerUnixSeconds() : FDateTime::UtcNow().ToUnixTimestamp();
	const bool bProtected = Profile.IsNewPlayerProtected(Now);
	if (bProtected != bNewInTown)
	{
		bNewInTown = bProtected;
		OnProfileChanged.Broadcast();
	}
}

FText ADabdabaPlayerState::GetPublicName() const
{
	return PublicName.IsEmpty() ? LOCTEXT("Stranger", "Stranger") : FText::FromString(PublicName);
}

FText ADabdabaPlayerState::GetStatusTag() const
{
	if (!bNewInTown)
	{
		return FText::GetEmpty();
	}
	const FString& Tag = DabdabaCharacterData::GetEconomy(DabdabaCharacterData::GetContent(this)).NewPlayerProtectionTag;
	return Tag.IsEmpty() ? LOCTEXT("NewInTown", "New in town") : FText::FromString(Tag);
}

void ADabdabaPlayerState::SetWardrobe(const TArray<FName>& ItemIds)
{
	if (HasAuthority())
	{
		Wardrobe = ItemIds;
	}
}

bool ADabdabaPlayerState::OwnsClothing(FName ItemId) const
{
	if (Wardrobe.Contains(ItemId))
	{
		return true;
	}
	const UDabdabaContentSubsystem* Content = DabdabaCharacterData::GetContent(this);
	const FDabdabaAppearanceRow* Row = Content && !ItemId.IsNone() ? Content->FindRow<FDabdabaAppearanceRow>(DabdabaCharacterTables::Appearance, ItemId) : nullptr;
	return Row && Row->bStarter;
}

void ADabdabaPlayerState::OnRep_Profile()
{
	OnProfileChanged.Broadcast();
}

void ADabdabaPlayerState::OnRep_Public()
{
	OnProfileChanged.Broadcast();
}

#undef LOCTEXT_NAMESPACE
