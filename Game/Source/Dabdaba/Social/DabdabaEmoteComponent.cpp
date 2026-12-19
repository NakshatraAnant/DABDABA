// Copyright DABDABA. All rights reserved.

#include "Social/DabdabaEmoteComponent.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Character/DabdabaCharacter.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/DabdabaComponentInjection.h"
#include "Core/DabdabaContentSubsystem.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
#include "LiveOps/DabdabaStoreSubsystem.h"
#include "Misc/PackageName.h"
#include "Social/DabdabaSocialTypes.h"

DABDABA_INJECT_COMPONENT(ADabdabaCharacter, UDabdabaEmoteComponent, EDabdabaInjectWhere::Server);

namespace
{
	const TCHAR* EmoteSlotName = TEXT("DabdabaEmotes");
}

UDabdabaEmoteComponent::UDabdabaEmoteComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UDabdabaEmoteComponent::BeginPlay()
{
	Super::BeginPlay();
	const APawn* Pawn = Cast<APawn>(GetOwner());
	if (Pawn && !IsRunningDedicatedServer() && Pawn->GetNetMode() != NM_DedicatedServer)
	{
		if (const UDabdabaEmoteSave* Saved = Cast<UDabdabaEmoteSave>(UGameplayStatics::LoadGameFromSlot(EmoteSlotName, 0)))
		{
			Loadout = Saved->Loadout;
		}
	}
}

std::vector<dabdaba::rules::FEmoteDef> UDabdabaEmoteComponent::LoadDefs(const UObject* WorldContext)
{
	std::vector<dabdaba::rules::FEmoteDef> Defs;
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	const UDabdabaContentSubsystem* Content = GameInstance ? GameInstance->GetSubsystem<UDabdabaContentSubsystem>() : nullptr;
	if (Content)
	{
		for (const FDabdabaEmoteRow* Row : Content->GetAllRows<FDabdabaEmoteRow>(TEXT("Emotes")))
		{
			dabdaba::rules::FEmoteDef Def;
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

std::set<std::string> UDabdabaEmoteComponent::GetOwnedCosmetics() const
{
	std::set<std::string> Owned;
	const UGameInstance* GameInstance = GetWorld()->GetGameInstance();
	if (const UDabdabaStoreSubsystem* Store = GameInstance ? GameInstance->GetSubsystem<UDabdabaStoreSubsystem>() : nullptr)
	{
		for (const FDabdabaStoreOffer& Offer : Store->GetCosmetics())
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

dabdaba::rules::FEmoteContext UDabdabaEmoteComponent::MakeContext() const
{
	dabdaba::rules::FEmoteContext Context;
	const ADabdabaCharacter* Character = Cast<ADabdabaCharacter>(GetOwner());
	Context.bInVehicle = Character && Character->GetCurrentVehicle() != nullptr;
	Context.bDowned = Character && Character->IsDowned();
	Context.NowSeconds = GetWorld()->GetTimeSeconds();
	Context.LastEmoteStartSeconds = LastStartSeconds;
	return Context;
}

bool UDabdabaEmoteComponent::PlayEmote(FName EmoteId, FName& OutReasonKey)
{
	using dabdaba::rules::EEmotePlayError;
	const EEmotePlayError Error = dabdaba::rules::CanPlayEmote(TCHAR_TO_UTF8(*EmoteId.ToString()), LoadDefs(this), GetOwnedCosmetics(), MakeContext());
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

bool UDabdabaEmoteComponent::ServerPlayEmote_Validate(FName)
{
	return true;
}

void UDabdabaEmoteComponent::ServerPlayEmote_Implementation(FName EmoteId)
{
	std::vector<dabdaba::rules::FEmoteDef> Defs = LoadDefs(this);
	// Ownership is cosmetic and was checked by the client; the server checks existence, state and spam.
	for (dabdaba::rules::FEmoteDef& Def : Defs)
	{
		Def.bDefaultOwned = true;
	}
	const bool bLocalAuthority = Cast<APawn>(GetOwner()) && Cast<APawn>(GetOwner())->IsLocallyControlled();
	dabdaba::rules::FEmoteContext Context = MakeContext();
	if (bLocalAuthority)
	{
		// A listen-server host already stamped the start time in PlayEmote.
		Context.LastEmoteStartSeconds = -1e9;
	}
	if (dabdaba::rules::CanPlayEmote(TCHAR_TO_UTF8(*EmoteId.ToString()), Defs, {}, Context) == dabdaba::rules::EEmotePlayError::Ok)
	{
		LastStartSeconds = GetWorld()->GetTimeSeconds();
		MulticastPlayEmote(EmoteId);
	}
}

void UDabdabaEmoteComponent::StopEmote()
{
	if (!Playing.IsNone())
	{
		ServerStopEmote();
	}
}

bool UDabdabaEmoteComponent::ServerStopEmote_Validate()
{
	return true;
}

void UDabdabaEmoteComponent::ServerStopEmote_Implementation()
{
	MulticastStopEmote();
}

void UDabdabaEmoteComponent::MulticastPlayEmote_Implementation(FName EmoteId)
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const UGameInstance* GameInstance = GetWorld()->GetGameInstance();
	const UDabdabaContentSubsystem* Content = GameInstance ? GameInstance->GetSubsystem<UDabdabaContentSubsystem>() : nullptr;
	const FDabdabaEmoteRow* Row = Content ? Content->FindRow<FDabdabaEmoteRow>(TEXT("Emotes"), EmoteId) : nullptr;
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

void UDabdabaEmoteComponent::PlayMontage(UAnimMontage* Montage)
{
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	UAnimInstance* Anim = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	if (Montage && Anim)
	{
		PlayingMontage = Montage;
		Anim->Montage_Play(Montage);
	}
}

void UDabdabaEmoteComponent::MulticastStopEmote_Implementation()
{
	Playing = NAME_None;
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	UAnimInstance* Anim = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	if (Anim && PlayingMontage.IsValid())
	{
		Anim->Montage_Stop(0.2f, PlayingMontage.Get());
	}
}

TArray<FString> UDabdabaEmoteComponent::GetLoadout() const
{
	const std::vector<dabdaba::rules::FEmoteDef> Defs = LoadDefs(this);
	std::vector<std::string> Slots;
	for (const FString& Item : Loadout)
	{
		Slots.push_back(TCHAR_TO_UTF8(*Item));
	}
	Slots = Loadout.Num() == 0 ? dabdaba::rules::DefaultEmoteLoadout(Defs) : dabdaba::rules::SanitiseEmoteLoadout(Slots, Defs, GetOwnedCosmetics());
	TArray<FString> Out;
	for (const std::string& Item : Slots)
	{
		Out.Add(UTF8_TO_TCHAR(Item.c_str()));
	}
	return Out;
}

bool UDabdabaEmoteComponent::SetLoadoutSlot(int32 Slot, FName EmoteId)
{
	TArray<FString> Current = GetLoadout();
	std::vector<std::string> Slots;
	for (const FString& Item : Current)
	{
		Slots.push_back(TCHAR_TO_UTF8(*Item));
	}
	const FString Id = EmoteId.IsNone() ? FString() : EmoteId.ToString();
	if (!Id.IsEmpty() && dabdaba::rules::ValidateEmoteSlot(Slot, TCHAR_TO_UTF8(*Id), Slots, LoadDefs(this), GetOwnedCosmetics()) != dabdaba::rules::EEmoteSlotError::Ok)
	{
		return false;
	}
	if (!Current.IsValidIndex(Slot))
	{
		return false;
	}
	Current[Slot] = Id;
	Loadout = Current;
	UDabdabaEmoteSave* Data = Cast<UDabdabaEmoteSave>(UGameplayStatics::CreateSaveGameObject(UDabdabaEmoteSave::StaticClass()));
	Data->Loadout = Loadout;
	UGameplayStatics::SaveGameToSlot(Data, EmoteSlotName, 0);
	return true;
}
