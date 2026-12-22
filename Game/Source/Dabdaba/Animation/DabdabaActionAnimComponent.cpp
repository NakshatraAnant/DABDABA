// Copyright DABDABA. All rights reserved.

#include "Animation/DabdabaActionAnimComponent.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequenceBase.h"
#include "Animation/DabdabaAnimInstance.h"
#include "Animation/DabdabaAnimTypes.h"
#include "Character/DabdabaCharacter.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/DabdabaComponentInjection.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

DABDABA_INJECT_COMPONENT(ADabdabaCharacter, UDabdabaActionAnimComponent, EDabdabaInjectWhere::Server);

DEFINE_LOG_CATEGORY_STATIC(LogDabdabaAnim, Log, All);

using namespace dabdaba::rules::anim;

UDabdabaActionAnimComponent::UDabdabaActionAnimComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UDabdabaActionAnimComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UDabdabaActionAnimComponent, State);
}

FName UDabdabaActionAnimComponent::SlotNameFor(const FString& CatalogueSlot)
{
	if (CatalogueSlot == TEXT("FullBody")) return TEXT("FullBody");
	if (CatalogueSlot == TEXT("UpperBody")) return TEXT("UpperBody");
	return NAME_None;
}

bool UDabdabaActionAnimComponent::IsPlayableKind(const FString& Kind)
{
	return Kind == TEXT("montage") || Kind == TEXT("sequence");
}

FName UDabdabaActionAnimComponent::ReasonKey(EActionAnimError Error)
{
	switch (Error)
	{
	case EActionAnimError::Ok: return NAME_None;
	case EActionAnimError::Unknown: return TEXT("Action.Error.Unknown");
	case EActionAnimError::NotRequestable: return TEXT("Action.Error.NotRequestable");
	case EActionAnimError::InVehicle: return TEXT("Action.Error.InVehicle");
	case EActionAnimError::Busy: return TEXT("Action.Error.Busy");
	case EActionAnimError::Downed: return TEXT("Action.Error.Downed");
	}
	return TEXT("Action.Error.Unknown");
}

FActionContext UDabdabaActionAnimComponent::MakeContext(bool bFromServer) const
{
	FActionContext Context;
	const ADabdabaCharacter* Character = Cast<ADabdabaCharacter>(GetOwner());
	Context.bFromServerEvent = bFromServer;
	Context.bInVehicle = Character && Character->GetCurrentVehicle() != nullptr;
	Context.bDowned = Character && Character->IsDowned();
	// A full-body clip that is not a loop runs to its end; loops (sitting, leaning) can be replaced at once.
	const FDabdabaAnimRow* Playing = State.Id.IsNone() ? nullptr : DabdabaAnim::FindRow(this, State.Id);
	Context.bBusy = Playing && !Playing->bLoop && Playing->Slot == TEXT("FullBody");
	return Context;
}

TArray<FName> UDabdabaActionAnimComponent::GetRequestableActions() const
{
	TArray<FName> Out;
	for (const FAnimDef& Def : DabdabaAnim::LoadDefs(this))
	{
		const FDabdabaAnimRow* Row = DabdabaAnim::FindRow(this, FName(UTF8_TO_TCHAR(Def.Id.c_str())));
		if (Def.bPlayerCanRequest && Row && IsPlayableKind(Row->Kind))
		{
			Out.Add(FName(UTF8_TO_TCHAR(Def.Id.c_str())));
		}
	}
	return Out;
}

bool UDabdabaActionAnimComponent::RequestAction(FName Id, FName& OutReasonKey)
{
	const FDabdabaAnimRow* Row = DabdabaAnim::FindRow(this, Id);
	if (!Row || !IsPlayableKind(Row->Kind))
	{
		OutReasonKey = ReasonKey(EActionAnimError::Unknown);
		return false;
	}
	const EActionAnimError Error = CanStartAction(TCHAR_TO_UTF8(*Id.ToString()), DabdabaAnim::LoadDefs(this), MakeContext(false));
	if (Error != EActionAnimError::Ok)
	{
		OutReasonKey = ReasonKey(Error);
		return false;
	}
	ServerRequestAction(Id);
	return true;
}

bool UDabdabaActionAnimComponent::ServerRequestAction_Validate(FName)
{
	return true;
}

void UDabdabaActionAnimComponent::ServerRequestAction_Implementation(FName Id)
{
	// The client checked already; a modified client gets the same answer here.
	StartOnServer(Id, false);
}

bool UDabdabaActionAnimComponent::PlayFromServer(FName Id)
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return false;
	}
	return StartOnServer(Id, true);
}

bool UDabdabaActionAnimComponent::StartOnServer(FName Id, bool bFromServer)
{
	const FDabdabaAnimRow* Row = DabdabaAnim::FindRow(this, Id);
	if (!Row || !IsPlayableKind(Row->Kind))
	{
		return false;
	}
	if (CanStartAction(TCHAR_TO_UTF8(*Id.ToString()), DabdabaAnim::LoadDefs(this), MakeContext(bFromServer)) != EActionAnimError::Ok)
	{
		return false;
	}
	State.Id = Id;
	++State.Serial;
	OnRep_State(); // the server and a listen host see it at once
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(EndTimer);
		if (!Row->bLoop && Row->DurationS > 0.f)
		{
			const uint8 Serial = State.Serial;
			World->GetTimerManager().SetTimer(EndTimer, FTimerDelegate::CreateUObject(this, &UDabdabaActionAnimComponent::ClearIfStill, Serial), Row->DurationS, false);
		}
	}
	return true;
}

void UDabdabaActionAnimComponent::ClearIfStill(uint8 SerialAtStart)
{
	if (State.Serial == SerialAtStart && !State.Id.IsNone())
	{
		State.Id = NAME_None;
		++State.Serial;
		OnRep_State();
	}
}

void UDabdabaActionAnimComponent::StopAction()
{
	if (State.Id.IsNone())
	{
		return;
	}
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		ClearIfStill(State.Serial);
	}
	else
	{
		ServerStopAction();
	}
}

bool UDabdabaActionAnimComponent::ServerStopAction_Validate()
{
	return true;
}

void UDabdabaActionAnimComponent::ServerStopAction_Implementation()
{
	// Players can stop their own social clips; a server clip (handcuffs, first aid) is stopped by its system.
	const FDabdabaAnimRow* Row = State.Id.IsNone() ? nullptr : DabdabaAnim::FindRow(this, State.Id);
	if (Row && Row->bPlayerCanRequest)
	{
		ClearIfStill(State.Serial);
	}
}

void UDabdabaActionAnimComponent::OnRep_State()
{
	if (GetNetMode() == NM_DedicatedServer && !State.Id.IsNone())
	{
		// The server plays root-motion clips too, so movement stays in step with what clients see.
		const FDabdabaAnimRow* Row = DabdabaAnim::FindRow(this, State.Id);
		if (!Row || !Row->bRootMotion)
		{
			return;
		}
	}
	if (State.Id.IsNone())
	{
		StopLocally();
	}
	else
	{
		PlayLocally();
	}
}

void UDabdabaActionAnimComponent::PlayLocally()
{
	const FDabdabaAnimRow* Row = DabdabaAnim::FindRow(this, State.Id);
	const FSoftObjectPath Path = Row ? DabdabaAnim::AssetPath(Row->Asset) : FSoftObjectPath();
	if (!Row || Path.IsNull())
	{
		return;
	}
	const FName Id = State.Id;
	const uint8 Serial = State.Serial;
	LocallyPlaying = Id;
	UAssetManager::GetStreamableManager().RequestAsyncLoad(Path, FStreamableDelegate::CreateWeakLambda(this, [this, Path, Id, Serial]()
	{
		if (State.Id != Id || State.Serial != Serial)
		{
			return; // something else started while it loaded
		}
		const ACharacter* Character = Cast<ACharacter>(GetOwner());
		UAnimInstance* Anim = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
		const FDabdabaAnimRow* Loaded = DabdabaAnim::FindRow(this, Id);
		if (!Anim || !Loaded)
		{
			return;
		}
		if (PlayingMontage.IsValid())
		{
			Anim->Montage_Stop(0.2f, PlayingMontage.Get());
		}
		UObject* Asset = Path.ResolveObject();
		if (UAnimMontage* Montage = Cast<UAnimMontage>(Asset))
		{
			PlayingMontage = Montage;
			Anim->Montage_Play(Montage);
		}
		else if (UAnimSequenceBase* Sequence = Cast<UAnimSequenceBase>(Asset))
		{
			const FName Slot = SlotNameFor(Loaded->Slot);
			if (!Slot.IsNone())
			{
				PlayingMontage = Anim->PlaySlotAnimationAsDynamicMontage(Sequence, Slot, 0.25f, 0.25f, 1.f, Loaded->bLoop ? 1000000 : 1);
			}
		}
		else
		{
			UE_LOG(LogDabdabaAnim, Warning, TEXT("Animation %s: %s is not a montage or sequence"), *Id.ToString(), *Path.ToString());
		}
	}));
}

void UDabdabaActionAnimComponent::StopLocally()
{
	LocallyPlaying = NAME_None;
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	UAnimInstance* Anim = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	if (Anim && PlayingMontage.IsValid())
	{
		Anim->Montage_Stop(0.25f, PlayingMontage.Get());
	}
	PlayingMontage = nullptr;
}

// ---------------------------------------------------------------- console commands (test builds)

#if !UE_BUILD_SHIPPING
namespace
{
	ADabdabaCharacter* LocalCharacter(UWorld* World)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		return PC ? Cast<ADabdabaCharacter>(PC->GetPawn()) : nullptr;
	}

	FAutoConsoleCommandWithWorldAndArgs GAnimPlay(TEXT("Dabdaba.Anim.Play"),
		TEXT("Dabdaba.Anim.Play <id>: plays a clip from animations.json on your character (as a server event when you are the host)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ADabdabaCharacter* Character = LocalCharacter(World);
			UDabdabaActionAnimComponent* Actions = Character ? Character->FindComponentByClass<UDabdabaActionAnimComponent>() : nullptr;
			if (!Actions || Args.Num() < 1)
			{
				UE_LOG(LogDabdabaAnim, Display, TEXT("Usage: Dabdaba.Anim.Play <id> (needs your character)"));
				return;
			}
			const FName Id(*Args[0]);
			if (Character->HasAuthority())
			{
				UE_LOG(LogDabdabaAnim, Display, TEXT("%s: %s"), *Id.ToString(), Actions->PlayFromServer(Id) ? TEXT("playing") : TEXT("refused"));
			}
			else
			{
				FName Reason;
				const bool bOk = Actions->RequestAction(Id, Reason);
				UE_LOG(LogDabdabaAnim, Display, TEXT("%s: %s"), *Id.ToString(), bOk ? TEXT("requested") : *Reason.ToString());
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GAnimStop(TEXT("Dabdaba.Anim.Stop"), TEXT("Stops the action clip on your character."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			ADabdabaCharacter* Character = LocalCharacter(World);
			if (UDabdabaActionAnimComponent* Actions = Character ? Character->FindComponentByClass<UDabdabaActionAnimComponent>() : nullptr)
			{
				Actions->StopAction();
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GAnimHit(TEXT("Dabdaba.Anim.Hit"),
		TEXT("Dabdaba.Anim.Hit [front|back|left|right] [strength 0-1]: shows a flinch on your character (looks only, no damage)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ADabdabaCharacter* Character = LocalCharacter(World);
			UDabdabaAnimInstance* Anim = Character && Character->GetMesh() ? Cast<UDabdabaAnimInstance>(Character->GetMesh()->GetAnimInstance()) : nullptr;
			if (!Anim)
			{
				UE_LOG(LogDabdabaAnim, Display, TEXT("Your character is not using UDabdabaAnimInstance."));
				return;
			}
			const FString Side = Args.Num() > 0 ? Args[0].ToLower() : TEXT("front");
			FVector Dir = Character->GetActorForwardVector();
			if (Side == TEXT("back")) Dir = -Dir;
			else if (Side == TEXT("right")) Dir = Character->GetActorRightVector();
			else if (Side == TEXT("left")) Dir = -Character->GetActorRightVector();
			Anim->AddHitReaction(Dir, Args.Num() > 1 ? FCString::Atof(*Args[1]) : 1.f);
		}));

	FAutoConsoleCommandWithWorldAndArgs GAnimList(TEXT("Dabdaba.Anim.List"), TEXT("Lists the animation catalogue by set and source."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			TMap<FString, int32> BySet;
			TMap<FString, int32> BySource;
			const UDabdabaActionAnimComponent* Context = nullptr;
			ADabdabaCharacter* Character = LocalCharacter(World);
			Context = Character ? Character->FindComponentByClass<UDabdabaActionAnimComponent>() : nullptr;
			const UObject* WorldContext = Context ? static_cast<const UObject*>(Context) : static_cast<const UObject*>(World);
			for (const FAnimDef& Def : DabdabaAnim::LoadDefs(WorldContext))
			{
				BySet.FindOrAdd(UTF8_TO_TCHAR(Def.Set.c_str()))++;
				if (const FDabdabaAnimRow* Row = DabdabaAnim::FindRow(WorldContext, FName(UTF8_TO_TCHAR(Def.Id.c_str()))))
				{
					BySource.FindOrAdd(Row->Source)++;
					if (Args.Num() > 0 && Def.Set == TCHAR_TO_UTF8(*Args[0]))
					{
						UE_LOG(LogDabdabaAnim, Display, TEXT("  %s  %s  %s"), *Row->Id, *Row->Kind, *Row->DisplayName);
					}
				}
			}
			for (const TPair<FString, int32>& Pair : BySet) UE_LOG(LogDabdabaAnim, Display, TEXT("set %s: %d"), *Pair.Key, Pair.Value);
			for (const TPair<FString, int32>& Pair : BySource) UE_LOG(LogDabdabaAnim, Display, TEXT("source %s: %d"), *Pair.Key, Pair.Value);
		}));
}
#endif
