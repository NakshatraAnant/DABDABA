// Copyright Dabdaba project. All rights reserved.

#include "Net/DabdabaPlayerController.h"

#include "Character/DabdabaCharacter.h"
#include "Components/GameFrameworkComponentManager.h"
#include "Engine/World.h"
#include "Net/DabdabaGameMode.h"
#include "Net/DabdabaNetSettings.h"
#include "Net/UnrealNetwork.h"

void ADabdabaPlayerController::PreInitializeComponents()
{
	Super::PreInitializeComponents();
	UGameFrameworkComponentManager::AddGameFrameworkComponentReceiver(this);
}

void ADabdabaPlayerController::BeginPlay()
{
	UGameFrameworkComponentManager::SendGameFrameworkComponentExtensionEvent(this, UGameFrameworkComponentManager::NAME_GameActorReady);
	Super::BeginPlay();
}

void ADabdabaPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UGameFrameworkComponentManager::RemoveGameFrameworkComponentReceiver(this);
	Super::EndPlay(EndPlayReason);
}

void ADabdabaPlayerController::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADabdabaPlayerController, OwnedCharacter);
}

void ADabdabaPlayerController::SetDabdabaCharacter(ADabdabaCharacter* InCharacter)
{
	OwnedCharacter = InCharacter;
}

ADabdabaCharacter* ADabdabaPlayerController::GetDabdabaCharacter() const
{
	return OwnedCharacter ? OwnedCharacter.Get() : Cast<ADabdabaCharacter>(GetPawn());
}

void ADabdabaPlayerController::PawnLeavingGame()
{
	ADabdabaCharacter* Body = GetDabdabaCharacter();
	if (Body)
	{
		if (ADabdabaGameMode* GameMode = GetWorld()->GetAuthGameMode<ADabdabaGameMode>())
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

void ADabdabaPlayerController::ClientWasKicked_Implementation(const FText& KickReason)
{
	Super::ClientWasKicked_Implementation(KickReason);
	LastKickReason = KickReason;
	UE_LOG(LogDabdabaNet, Log, TEXT("Removed from the server: %s"), *KickReason.ToString());
}
