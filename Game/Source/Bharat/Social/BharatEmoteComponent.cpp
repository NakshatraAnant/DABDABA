// Copyright [Working title]. All rights reserved.

#include "Social/BharatEmoteComponent.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Character/BharatCharacter.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/BharatComponentInjection.h"
#include "Core/BharatContentSubsystem.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
#include "LiveOps/BharatStoreSubsystem.h"
#include "Misc/PackageName.h"
#include "Social/BharatSocialTypes.h"

BHARAT_INJECT_COMPONENT(ABharatCharacter, UBharatEmoteComponent, EBharatInjectWhere::Server);

namespace
{
	const TCHAR* EmoteSlotName = TEXT("BharatEmotes");
}

UBharatEmoteComponent::UBharatEmoteComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UBharatEmoteComponent::BeginPlay()
{
	Super::BeginPlay();
	const APawn* Pawn = Cast<APawn>(GetOwner());
	if (Pawn && !IsRunningDedicatedServer() && Pawn->GetNetMode() != NM_DedicatedServer)
	{
		if (const UBharatEmoteSave* Saved = Cast<UBharatEmoteSave>(UGameplayStatics::LoadGameFromSlot(EmoteSlotName, 0)))
		{
			Loadout = Saved->Loadout;
		}
	}
}

std::vector<bharat::rules::FEmoteDef> UBharatEmoteComponent::LoadDefs(const UObject* WorldContext)
{
	std::vector<bharat::rules::FEmoteDef> Defs;
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	const UBharatContentSubsystem* Content = GameInstance ? GameInstance->GetSubsystem<UBharatContentSubsystem>() : nullptr;
	if (Content)
	{
		for (const FBharatEmoteRow* Row : Content->GetAllRows<FBharatEmoteRow>(TEXT("Emotes")))
		{
			bharat::rules::FEmoteDef Def;
			Def.Id = TCHAR_TO_UTF8(*Row->Id);
			Def.bDefaultOwned = Row->bDefaultOwned;
			Def.bAllowedInVehicle = Row->bAllowedInVehicle;
			Def.DurationSeconds = Row->DurationS;
			Def.bLoop = Row->bLoop;
			Defs.push_back(Def);
		}
	}
	return Defs;
}

std::set<std::string> UBharatEmoteComponent::GetOwnedCosmetics() const
{
	std::set<std::string> Owned;
	const UGameInstance* GameInstance = GetWorld()->GetGameInstance();
	if (const UBharatStoreSubsystem* Store = GameInstance ? GameInstance->GetSubsystem<UBharatStoreSubsystem>() : nullptr)
	{
		for (const FBharatStoreOffer& Offer : Store->GetCosmetics())
		{
			if (Offer.bOwned)
			{
				Owned.insert(TCHAR_TO_UTF8(*Offer.Id));
			}
		}
		for (const FString& Id : Store->GetOwnedCosmetics())
		{
			Owned.insert(TCHAR_TO_UTF8(*Id));
		}
	}
	return Owned;
}

bharat::rules::FEmoteContext UBharatEmoteComponent::MakeContext() const
{
	bharat::rules::FEmoteContext Context;
	const ABharatCharacter* Character = Cast<ABharatCharacter>(GetOwner());
	Context.bInVehicle = Character && Character->GetCurrentVehicle() != nullptr;
	Context.bDowned = Character && Character->IsDowned();
	Context.NowSeconds = GetWorld()->GetTimeSeconds();
	Context.LastEmoteStartSeconds = LastStartSeconds;
	return Context;
}

bool UBharatEmoteComponent::PlayEmote(FName EmoteId, FName& OutReasonKey)
{
	using bharat::rules::EEmotePlayError;
	const EEmotePlayError Error = bharat::rules::CanPlayEmote(TCHAR_TO_UTF8(*EmoteId.ToString()), LoadDefs(this), GetOwnedCosmetics(), MakeContext());
	switch (Error)
	{
	case EEmotePlayError::Ok:
		LastStartSeconds = GetWorld()->GetTimeSeconds();
		ServerPlayEmote(EmoteId);
		return true;
	case EEmotePlayError::NotOwned: OutReasonKey = TEXT("Emote.Error.NotOwned"); break;
	case EEmotePlayError::InVehicle: OutReasonKey = TEXT("Emote.Error.InVehicle"); break;
	case EEmotePlayError::Downed: OutReasonKey = TEXT("Emote.Error.Downed"); break;
	default: OutReasonKey = TEXT("Emote.Error.Wait"); break;
	}
	return false;
}

bool UBharatEmoteComponent::ServerPlayEmote_Validate(FName)
{
	return true;
}

void UBharatEmoteComponent::ServerPlayEmote_Implementation(FName EmoteId)
{
	std::vector<bharat::rules::FEmoteDef> Defs = LoadDefs(this);
	// Ownership is cosmetic and was checked by the client; the server checks existence, state and spam.
	for (bharat::rules::FEmoteDef& Def : Defs)
	{
		Def.bDefaultOwned = true;
	}
	const bool bLocalAuthority = Cast<APawn>(GetOwner()) && Cast<APawn>(GetOwner())->IsLocallyControlled();
	bharat::rules::FEmoteContext Context = MakeContext();
	if (bLocalAuthority)
	{
		// A listen-server host already stamped the start time in PlayEmote.
		Context.LastEmoteStartSeconds = -1e9;
	}
	if (bharat::rules::CanPlayEmote(TCHAR_TO_UTF8(*EmoteId.ToString()), Defs, {}, Context) == bharat::rules::EEmotePlayError::Ok)
	{
		LastStartSeconds = GetWorld()->GetTimeSeconds();
		MulticastPlayEmote(EmoteId);
	}
}

void UBharatEmoteComponent::StopEmote()
{
	if (!Playing.IsNone())
	{
		ServerStopEmote();
	}
}

bool UBharatEmoteComponent::ServerStopEmote_Validate()
{
	return true;
}

void UBharatEmoteComponent::ServerStopEmote_Implementation()
{
	MulticastStopEmote();
}

void UBharatEmoteComponent::MulticastPlayEmote_Implementation(FName EmoteId)
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const UGameInstance* GameInstance = GetWorld()->GetGameInstance();
	const UBharatContentSubsystem* Content = GameInstance ? GameInstance->GetSubsystem<UBharatContentSubsystem>() : nullptr;
	const FBharatEmoteRow* Row = Content ? Content->FindRow<FBharatEmoteRow>(TEXT("Emotes"), EmoteId) : nullptr;
	if (!Row || Row->Anim.IsEmpty())
	{
		return;
	}
	Playing = EmoteId;
	const FString ObjectPath = Row->Anim.Contains(TEXT(".")) ? Row->Anim : FString::Printf(TEXT("%s.%s"), *Row->Anim, *FPackageName::GetShortName(Row->Anim));
	const FSoftObjectPath Path(ObjectPath);
	UAssetManager::GetStreamableManager().RequestAsyncLoad(Path, FStreamableDelegate::CreateWeakLambda(this, [this, Path, EmoteId]()
	{
		if (Playing == EmoteId)
		{
			PlayMontage(Cast<UAnimMontage>(Path.ResolveObject()));
		}
	}));
}

void UBharatEmoteComponent::PlayMontage(UAnimMontage* Montage)
{
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	UAnimInstance* Anim = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	if (Montage && Anim)
	{
		PlayingMontage = Montage;
		Anim->Montage_Play(Montage);
	}
}

void UBharatEmoteComponent::MulticastStopEmote_Implementation()
{
	Playing = NAME_None;
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	UAnimInstance* Anim = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	if (Anim && PlayingMontage.IsValid())
	{
		Anim->Montage_Stop(0.2f, PlayingMontage.Get());
	}
}

TArray<FString> UBharatEmoteComponent::GetLoadout() const
{
	const std::vector<bharat::rules::FEmoteDef> Defs = LoadDefs(this);
	std::vector<std::string> Slots;
	for (const FString& Item : Loadout)
	{
		Slots.push_back(TCHAR_TO_UTF8(*Item));
	}
	Slots = Loadout.Num() == 0 ? bharat::rules::DefaultEmoteLoadout(Defs) : bharat::rules::SanitiseEmoteLoadout(Slots, Defs, GetOwnedCosmetics());
	TArray<FString> Out;
	for (const std::string& Item : Slots)
	{
		Out.Add(UTF8_TO_TCHAR(Item.c_str()));
	}
	return Out;
}

bool UBharatEmoteComponent::SetLoadoutSlot(int32 Slot, FName EmoteId)
{
	TArray<FString> Current = GetLoadout();
	std::vector<std::string> Slots;
	for (const FString& Item : Current)
	{
		Slots.push_back(TCHAR_TO_UTF8(*Item));
	}
	const FString Id = EmoteId.IsNone() ? FString() : EmoteId.ToString();
	if (!Id.IsEmpty() && bharat::rules::ValidateEmoteSlot(Slot, TCHAR_TO_UTF8(*Id), Slots, LoadDefs(this), GetOwnedCosmetics()) != bharat::rules::EEmoteSlotError::Ok)
	{
		return false;
	}
	if (!Current.IsValidIndex(Slot))
	{
		return false;
	}
	Current[Slot] = Id;
	Loadout = Current;
	UBharatEmoteSave* Data = Cast<UBharatEmoteSave>(UGameplayStatics::CreateSaveGameObject(UBharatEmoteSave::StaticClass()));
	Data->Loadout = Loadout;
	UGameplayStatics::SaveGameToSlot(Data, EmoteSlotName, 0);
	return true;
}
