// Copyright Bharat project. All rights reserved.

#include "Net/BharatPlayerState.h"

#include "Character/BharatCharacterData.h"
#include "Character/BharatProgressionComponent.h"
#include "Components/GameFrameworkComponentManager.h"
#include "Core/BharatContentSubsystem.h"
#include "Core/BharatTimeSubsystem.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "BharatPlayerState"

ABharatPlayerState::ABharatPlayerState()
{
	Progression = CreateDefaultSubobject<UBharatProgressionComponent>(TEXT("Progression"));
	SetNetUpdateFrequency(10.f);
}

void ABharatPlayerState::PreInitializeComponents()
{
	Super::PreInitializeComponents();
	UGameFrameworkComponentManager::AddGameFrameworkComponentReceiver(this);
}

void ABharatPlayerState::BeginPlay()
{
	UGameFrameworkComponentManager::SendGameFrameworkComponentExtensionEvent(this, UGameFrameworkComponentManager::NAME_GameActorReady);
	Super::BeginPlay();
	if (HasAuthority())
	{
		GetWorldTimerManager().SetTimer(ProtectionTimer, this, &ABharatPlayerState::RefreshProtection, 10.f, true);
	}
}

void ABharatPlayerState::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(ProtectionTimer);
	UGameFrameworkComponentManager::RemoveGameFrameworkComponentReceiver(this);
	Super::EndPlay(EndPlayReason);
}

void ABharatPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ABharatPlayerState, Profile, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(ABharatPlayerState, Wardrobe, COND_OwnerOnly);
	DOREPLIFETIME(ABharatPlayerState, PublicCharacterId);
	DOREPLIFETIME(ABharatPlayerState, PublicUserId);
	DOREPLIFETIME(ABharatPlayerState, PublicName);
	DOREPLIFETIME(ABharatPlayerState, PublicFaction);
	DOREPLIFETIME(ABharatPlayerState, bNewInTown);
}

void ABharatPlayerState::SetProfile(const FBharatPlayerProfile& NewProfile)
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

void ABharatPlayerState::RefreshProtection()
{
	const UWorld* World = GetWorld();
	const UBharatTimeSubsystem* Time = World ? World->GetSubsystem<UBharatTimeSubsystem>() : nullptr;
	const int64 Now = Time ? Time->GetServerUnixSeconds() : FDateTime::UtcNow().ToUnixTimestamp();
	const bool bProtected = Profile.IsNewPlayerProtected(Now);
	if (bProtected != bNewInTown)
	{
		bNewInTown = bProtected;
		OnProfileChanged.Broadcast();
	}
}

FText ABharatPlayerState::GetPublicName() const
{
	return PublicName.IsEmpty() ? LOCTEXT("Stranger", "Stranger") : FText::FromString(PublicName);
}

FText ABharatPlayerState::GetStatusTag() const
{
	if (!bNewInTown)
	{
		return FText::GetEmpty();
	}
	const FString& Tag = BharatCharacterData::GetEconomy(BharatCharacterData::GetContent(this)).NewPlayerProtectionTag;
	return Tag.IsEmpty() ? LOCTEXT("NewInTown", "New in town") : FText::FromString(Tag);
}

void ABharatPlayerState::SetWardrobe(const TArray<FName>& ItemIds)
{
	if (HasAuthority())
	{
		Wardrobe = ItemIds;
	}
}

bool ABharatPlayerState::OwnsClothing(FName ItemId) const
{
	if (Wardrobe.Contains(ItemId))
	{
		return true;
	}
	const UBharatContentSubsystem* Content = BharatCharacterData::GetContent(this);
	const FBharatAppearanceRow* Row = Content && !ItemId.IsNone() ? Content->FindRow<FBharatAppearanceRow>(BharatCharacterTables::Appearance, ItemId) : nullptr;
	return Row && Row->bStarter;
}

void ABharatPlayerState::OnRep_Profile()
{
	OnProfileChanged.Broadcast();
}

void ABharatPlayerState::OnRep_Public()
{
	OnProfileChanged.Broadcast();
}

#undef LOCTEXT_NAMESPACE
