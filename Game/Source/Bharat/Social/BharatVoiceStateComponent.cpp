// Copyright [Working title]. All rights reserved.

#include "Social/BharatVoiceStateComponent.h"

#include "Core/BharatComponentInjection.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Net/BharatPlayerState.h"
#include "Net/UnrealNetwork.h"
#include "Social/BharatVoiceSubsystem.h"

BHARAT_INJECT_COMPONENT(ABharatPlayerState, UBharatVoiceStateComponent, EBharatInjectWhere::Server);

UBharatVoiceStateComponent::UBharatVoiceStateComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UBharatVoiceStateComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UBharatVoiceStateComponent, Mode);
	DOREPLIFETIME(UBharatVoiceStateComponent, ParticipantId);
}

UBharatVoiceStateComponent* UBharatVoiceStateComponent::Get(const AActor* PlayerState)
{
	return PlayerState ? PlayerState->FindComponentByClass<UBharatVoiceStateComponent>() : nullptr;
}

bool UBharatVoiceStateComponent::GrantRoomAccess(const FString& RoomName, const FString& InParticipantId, const FString& Credentials)
{
	const ABharatPlayerState* PlayerState = Cast<ABharatPlayerState>(GetOwner());
	if (!PlayerState || !PlayerState->HasAuthority() || !PlayerState->GetProfile().bVoiceEligible)
	{
		return false;
	}
	ParticipantId = InParticipantId;
	ClientRoomAccess(RoomName, InParticipantId, Credentials);
	return true;
}

void UBharatVoiceStateComponent::RevokeRoomAccess()
{
	ParticipantId.Reset();
	ClientRoomAccess(FString(), FString(), FString());
}

bool UBharatVoiceStateComponent::ServerSetMode_Validate(EBharatVoiceMode NewMode)
{
	return NewMode <= EBharatVoiceMode::Shout;
}

void UBharatVoiceStateComponent::ServerSetMode_Implementation(EBharatVoiceMode NewMode)
{
	Mode = NewMode;
}

void UBharatVoiceStateComponent::ClientRoomAccess_Implementation(const FString& RoomName, const FString& InParticipantId, const FString& Credentials)
{
	const UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	if (UBharatVoiceSubsystem* Voice = GameInstance ? GameInstance->GetSubsystem<UBharatVoiceSubsystem>() : nullptr)
	{
		Voice->SetRoomAccess({RoomName, InParticipantId, Credentials});
	}
}
