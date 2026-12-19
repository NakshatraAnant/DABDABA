// Copyright DABDABA. All rights reserved.

#include "Social/DabdabaVoiceStateComponent.h"

#include "Core/DabdabaComponentInjection.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Net/DabdabaPlayerState.h"
#include "Net/UnrealNetwork.h"
#include "Social/DabdabaVoiceSubsystem.h"

DABDABA_INJECT_COMPONENT(ADabdabaPlayerState, UDabdabaVoiceStateComponent, EDabdabaInjectWhere::Server);

UDabdabaVoiceStateComponent::UDabdabaVoiceStateComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UDabdabaVoiceStateComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UDabdabaVoiceStateComponent, Mode);
	DOREPLIFETIME(UDabdabaVoiceStateComponent, ParticipantId);
}

UDabdabaVoiceStateComponent* UDabdabaVoiceStateComponent::Get(const AActor* PlayerState)
{
	return PlayerState ? PlayerState->FindComponentByClass<UDabdabaVoiceStateComponent>() : nullptr;
}

bool UDabdabaVoiceStateComponent::GrantRoomAccess(const FString& RoomName, const FString& InParticipantId, const FString& Credentials)
{
	const ADabdabaPlayerState* PlayerState = Cast<ADabdabaPlayerState>(GetOwner());
	if (!PlayerState || !PlayerState->HasAuthority() || !PlayerState->GetProfile().bVoiceEligible)
	{
		return false;
	}
	ParticipantId = InParticipantId;
	ClientRoomAccess(RoomName, InParticipantId, Credentials);
	return true;
}

void UDabdabaVoiceStateComponent::RevokeRoomAccess()
{
	ParticipantId.Reset();
	ClientRoomAccess(FString(), FString(), FString());
}

bool UDabdabaVoiceStateComponent::ServerSetMode_Validate(EDabdabaVoiceMode NewMode)
{
	return NewMode <= EDabdabaVoiceMode::Shout;
}

void UDabdabaVoiceStateComponent::ServerSetMode_Implementation(EDabdabaVoiceMode NewMode)
{
	Mode = NewMode;
}

void UDabdabaVoiceStateComponent::ClientRoomAccess_Implementation(const FString& RoomName, const FString& InParticipantId, const FString& Credentials)
{
	const UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	if (UDabdabaVoiceSubsystem* Voice = GameInstance ? GameInstance->GetSubsystem<UDabdabaVoiceSubsystem>() : nullptr)
	{
		Voice->SetRoomAccess({RoomName, InParticipantId, Credentials});
	}
}
