// Copyright [Working title]. All rights reserved.

#include "History/BharatHistoryPlayerComponent.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "History/BharatHistoryGameMode.h"
#include "History/BharatHistoryGameState.h"
#include "History/BharatHistoryMissionDefinition.h"
#include "History/BharatHistorySubsystem.h"
#include "Net/BharatServerTravelSubsystem.h"
#include "Net/UnrealNetwork.h"

UBharatHistoryPlayerComponent::UBharatHistoryPlayerComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UBharatHistoryPlayerComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UBharatHistoryPlayerComponent, SideId);
	DOREPLIFETIME(UBharatHistoryPlayerComponent, Clothing);
	DOREPLIFETIME(UBharatHistoryPlayerComponent, CarriedItems);
	DOREPLIFETIME(UBharatHistoryPlayerComponent, bWeaponsEnabled);
	DOREPLIFETIME(UBharatHistoryPlayerComponent, Suspicion);
}

APlayerController* UBharatHistoryPlayerComponent::GetController() const
{
	return Cast<APlayerController>(GetOwner());
}

APawn* UBharatHistoryPlayerComponent::GetPawn() const
{
	const APlayerController* Controller = GetController();
	return Controller ? Controller->GetPawn() : nullptr;
}

ABharatHistoryGameMode* UBharatHistoryPlayerComponent::GetGameMode() const
{
	return GetWorld() ? GetWorld()->GetAuthGameMode<ABharatHistoryGameMode>() : nullptr;
}

void UBharatHistoryPlayerComponent::ServerInteract_Implementation(AActor* Target)
{
	ABharatHistoryGameMode* GameMode = GetGameMode();
	if (GameMode && IsValid(Target))
	{
		GameMode->HandleInteract(*this, *Target);
	}
}

void UBharatHistoryPlayerComponent::ServerSetDialInput_Implementation(float MetresPerSecond)
{
	// The radio rules clamp the rate; only a non-finite value could get past a clamp.
	DialInput = FMath::IsFinite(MetresPerSecond) ? MetresPerSecond : 0.f;
}

void UBharatHistoryPlayerComponent::ServerSetOnAir_Implementation(bool bOn)
{
	if (ABharatHistoryGameMode* GameMode = GetGameMode())
	{
		GameMode->HandleSetOnAir(*this, bOn);
	}
}

void UBharatHistoryPlayerComponent::ServerChooseSide_Implementation(FName NewSideId)
{
	if (ABharatHistoryGameMode* GameMode = GetGameMode())
	{
		GameMode->HandleChooseSide(*this, NewSideId);
	}
}

void UBharatHistoryPlayerComponent::ServerSetReady_Implementation()
{
	bReady = true;
}

void UBharatHistoryPlayerComponent::ServerSubmitQuiz_Implementation(const TArray<int32>& Answers)
{
	if (ABharatHistoryGameMode* GameMode = GetGameMode())
	{
		GameMode->HandleQuiz(*this, Answers);
	}
}

void UBharatHistoryPlayerComponent::ClientPlayLine_Implementation(FName LineId)
{
	const UBharatHistorySubsystem* History = UBharatHistorySubsystem::Get(this);
	const ABharatHistoryGameState* State = GetWorld() ? GetWorld()->GetGameState<ABharatHistoryGameState>() : nullptr;
	const UBharatHistoryMissionDefinition* Mission = History && State ? History->GetMission(State->GetMissionId()) : nullptr;
	const FBharatHistoryDialogueLine* Line = Mission ? Mission->Dialogue.FindByPredicate([LineId](const FBharatHistoryDialogueLine& L) { return L.Id == LineId; }) : nullptr;
	if (Line)
	{
		OnLinePlayed.Broadcast(*Line);
	}
}

void UBharatHistoryPlayerComponent::ClientNotice_Implementation(const FText& Message)
{
	OnNotice.Broadcast(Message);
}

void UBharatHistoryPlayerComponent::ClientMissionCompleted_Implementation(const FBharatHistoryCompletion& Completion)
{
	if (UBharatHistorySubsystem* History = UBharatHistorySubsystem::Get(this))
	{
		History->NotifyMissionCompleted(Completion);
	}
}

void UBharatHistoryPlayerComponent::ClientReturnToCity_Implementation()
{
	ReturnToCity();
}

void UBharatHistoryPlayerComponent::ReturnToCity()
{
	const APlayerController* Controller = GetController();
	UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	if (!Controller || !Controller->IsLocalController() || !GameInstance)
	{
		return;
	}
	// The travel subsystem kept the transform given to TravelToSession, so the player lands on the same spot.
	if (UBharatServerTravelSubsystem* Travel = GameInstance->GetSubsystem<UBharatServerTravelSubsystem>())
	{
		Travel->ReturnToCity();
	}
}

void UBharatHistoryPlayerComponent::SetSide(FName InSideId, const TArray<FName>& InClothing, bool bInWeaponsEnabled)
{
	SideId = InSideId;
	Clothing = InClothing;
	bWeaponsEnabled = bInWeaponsEnabled;
	OnRep_Player();
}

void UBharatHistoryPlayerComponent::SetCarriedItems(const TArray<FName>& Items)
{
	CarriedItems = Items;
	OnRep_Player();
}

void UBharatHistoryPlayerComponent::AddItem(FName ItemId)
{
	CarriedItems.Add(ItemId);
	OnRep_Player();
}

bool UBharatHistoryPlayerComponent::RemoveItem(FName ItemId)
{
	if (CarriedItems.RemoveSingle(ItemId) == 0)
	{
		return false;
	}
	OnRep_Player();
	return true;
}

void UBharatHistoryPlayerComponent::SetSuspicion(float Value)
{
	Suspicion = Value;
}

int32 UBharatHistoryPlayerComponent::CountContraband(const FBharatHistoryMechanics& Mechanics) const
{
	int32 Count = 0;
	for (const FName& Item : CarriedItems)
	{
		Count += Mechanics.ContrabandItems.FindRef(Item);
	}
	return Count;
}

float UBharatHistoryPlayerComponent::GetConcealment(const FBharatHistoryMechanics& Mechanics) const
{
	float Best = 0.f;
	for (const FName& Item : CarriedItems)
	{
		Best = FMath::Max(Best, Mechanics.ConcealmentItems.FindRef(Item));
	}
	return Best;
}

void UBharatHistoryPlayerComponent::OnRep_Player()
{
	OnPlayerStateChanged.Broadcast();
}
