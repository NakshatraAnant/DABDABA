// Copyright Bharat project. All rights reserved.

#include "Net/BharatPlayerController.h"

#include "Character/BharatCharacter.h"
#include "Components/GameFrameworkComponentManager.h"
#include "Engine/World.h"
#include "Net/BharatGameMode.h"
#include "Net/BharatNetSettings.h"
#include "Net/UnrealNetwork.h"

void ABharatPlayerController::PreInitializeComponents()
{
	Super::PreInitializeComponents();
	UGameFrameworkComponentManager::AddGameFrameworkComponentReceiver(this);
}

void ABharatPlayerController::BeginPlay()
{
	UGameFrameworkComponentManager::SendGameFrameworkComponentExtensionEvent(this, UGameFrameworkComponentManager::NAME_GameActorReady);
	Super::BeginPlay();
}

void ABharatPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UGameFrameworkComponentManager::RemoveGameFrameworkComponentReceiver(this);
	Super::EndPlay(EndPlayReason);
}

void ABharatPlayerController::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABharatPlayerController, OwnedCharacter);
}

void ABharatPlayerController::SetBharatCharacter(ABharatCharacter* InCharacter)
{
	OwnedCharacter = InCharacter;
}

ABharatCharacter* ABharatPlayerController::GetBharatCharacter() const
{
	return OwnedCharacter ? OwnedCharacter.Get() : Cast<ABharatCharacter>(GetPawn());
}

void ABharatPlayerController::PawnLeavingGame()
{
	ABharatCharacter* Body = GetBharatCharacter();
	if (Body)
	{
		if (ABharatGameMode* GameMode = GetWorld()->GetAuthGameMode<ABharatGameMode>())
		{
			GameMode->SaveCharacter(Body);
		}
	}
	if (GetPawn() && GetPawn() != Body)
	{
		// The player was driving: the vehicle stays in the world, only the body leaves with its player.
		UnPossess();
		if (Body)
		{
			Body->SetCurrentVehicle(nullptr);
			Body->Destroy();
		}
		return;
	}
	Super::PawnLeavingGame();
}

void ABharatPlayerController::ClientWasKicked_Implementation(const FText& KickReason)
{
	Super::ClientWasKicked_Implementation(KickReason);
	LastKickReason = KickReason;
	UE_LOG(LogBharatNet, Log, TEXT("Removed from the server: %s"), *KickReason.ToString());
}
