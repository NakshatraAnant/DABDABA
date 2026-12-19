// Copyright DABDABA. All rights reserved.

#include "History/DabdabaHistoryPlayerComponent.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "History/DabdabaHistoryGameMode.h"
#include "History/DabdabaHistoryGameState.h"
#include "History/DabdabaHistoryMissionDefinition.h"
#include "History/DabdabaHistorySubsystem.h"
#include "Net/DabdabaServerTravelSubsystem.h"
#include "Net/UnrealNetwork.h"

UDabdabaHistoryPlayerComponent::UDabdabaHistoryPlayerComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UDabdabaHistoryPlayerComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UDabdabaHistoryPlayerComponent, SideId);
	DOREPLIFETIME(UDabdabaHistoryPlayerComponent, Clothing);
	DOREPLIFETIME(UDabdabaHistoryPlayerComponent, CarriedItems);
	DOREPLIFETIME(UDabdabaHistoryPlayerComponent, bWeaponsEnabled);
	DOREPLIFETIME(UDabdabaHistoryPlayerComponent, Suspicion);
}

APlayerController* UDabdabaHistoryPlayerComponent::GetController() const
{
	return Cast<APlayerController>(GetOwner());
}

APawn* UDabdabaHistoryPlayerComponent::GetPawn() const
{
	const APlayerController* Controller = GetController();
	return Controller ? Controller->GetPawn() : nullptr;
}

ADabdabaHistoryGameMode* UDabdabaHistoryPlayerComponent::GetGameMode() const
{
	return GetWorld() ? GetWorld()->GetAuthGameMode<ADabdabaHistoryGameMode>() : nullptr;
}

void UDabdabaHistoryPlayerComponent::ServerInteract_Implementation(AActor* Target)
{
	ADabdabaHistoryGameMode* GameMode = GetGameMode();
	if (GameMode && IsValid(Target))
	{
		GameMode->HandleInteract(*this, *Target);
	}
}

void UDabdabaHistoryPlayerComponent::ServerSetDialInput_Implementation(float MetresPerSecond)
{
	// The radio rules clamp the rate; only a non-finite value could get past a clamp.
	DialInput = FMath::IsFinite(MetresPerSecond) ? MetresPerSecond : 0.f;
}

void UDabdabaHistoryPlayerComponent::ServerSetOnAir_Implementation(bool bOn)
{
	if (ADabdabaHistoryGameMode* GameMode = GetGameMode())
	{
		GameMode->HandleSetOnAir(*this, bOn);
	}
}

void UDabdabaHistoryPlayerComponent::ServerChooseSide_Implementation(FName NewSideId)
{
	if (ADabdabaHistoryGameMode* GameMode = GetGameMode())
	{
		GameMode->HandleChooseSide(*this, NewSideId);
	}
}

void UDabdabaHistoryPlayerComponent::ServerSetReady_Implementation()
{
	bReady = true;
}

void UDabdabaHistoryPlayerComponent::ServerSubmitQuiz_Implementation(const TArray<int32>& Answers)
{
	if (ADabdabaHistoryGameMode* GameMode = GetGameMode())
	{
		GameMode->HandleQuiz(*this, Answers);
	}
}

void UDabdabaHistoryPlayerComponent::ClientPlayLine_Implementation(FName LineId)
{
	const UDabdabaHistorySubsystem* History = UDabdabaHistorySubsystem::Get(this);
	const ADabdabaHistoryGameState* State = GetWorld() ? GetWorld()->GetGameState<ADabdabaHistoryGameState>() : nullptr;
	const UDabdabaHistoryMissionDefinition* Mission = History && State ? History->GetMission(State->GetMissionId()) : nullptr;
	const FDabdabaHistoryDialogueLine* Line = Mission ? Mission->Dialogue.FindByPredicate([LineId](const FDabdabaHistoryDialogueLine& L) { return L.Id == LineId; }) : nullptr;
	if (Line)
	{
		OnLinePlayed.Broadcast(*Line);
	}
}

void UDabdabaHistoryPlayerComponent::ClientNotice_Implementation(const FText& Message)
{
	OnNotice.Broadcast(Message);
}

void UDabdabaHistoryPlayerComponent::ClientMissionCompleted_Implementation(const FDabdabaHistoryCompletion& Completion)
{
	if (UDabdabaHistorySubsystem* History = UDabdabaHistorySubsystem::Get(this))
	{
		History->NotifyMissionCompleted(Completion);
	}
}

void UDabdabaHistoryPlayerComponent::ClientReturnToCity_Implementation()
{
	ReturnToCity();
}

void UDabdabaHistoryPlayerComponent::ReturnToCity()
{
	const APlayerController* Controller = GetController();
	UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	if (!Controller || !Controller->IsLocalController() || !GameInstance)
	{
		return;
	}
	// The travel subsystem kept the transform given to TravelToSession, so the player lands on the same spot.
	if (UDabdabaServerTravelSubsystem* Travel = GameInstance->GetSubsystem<UDabdabaServerTravelSubsystem>())
	{
		Travel->ReturnToCity();
	}
}

void UDabdabaHistoryPlayerComponent::SetSide(FName InSideId, const TArray<FName>& InClothing, bool bInWeaponsEnabled)
{
	SideId = InSideId;
	Clothing = InClothing;
	bWeaponsEnabled = bInWeaponsEnabled;
	OnRep_Player();
}

void UDabdabaHistoryPlayerComponent::SetCarriedItems(const TArray<FName>& Items)
{
	CarriedItems = Items;
	OnRep_Player();
}

void UDabdabaHistoryPlayerComponent::AddItem(FName ItemId)
{
	CarriedItems.Add(ItemId);
	OnRep_Player();
}

bool UDabdabaHistoryPlayerComponent::RemoveItem(FName ItemId)
{
	if (CarriedItems.RemoveSingle(ItemId) == 0)
	{
		return false;
	}
	OnRep_Player();
	return true;
}

void UDabdabaHistoryPlayerComponent::SetSuspicion(float Value)
{
	Suspicion = Value;
}

int32 UDabdabaHistoryPlayerComponent::CountContraband(const FDabdabaHistoryMechanics& Mechanics) const
{
	int32 Count = 0;
	for (const FName& Item : CarriedItems)
	{
		Count += Mechanics.ContrabandItems.FindRef(Item);
	}
	return Count;
}

float UDabdabaHistoryPlayerComponent::GetConcealment(const FDabdabaHistoryMechanics& Mechanics) const
{
	float Best = 0.f;
	for (const FName& Item : CarriedItems)
	{
		Best = FMath::Max(Best, Mechanics.ConcealmentItems.FindRef(Item));
	}
	return Best;
}

void UDabdabaHistoryPlayerComponent::OnRep_Player()
{
	OnPlayerStateChanged.Broadcast();
}
