// Copyright DABDABA. All rights reserved.

#include "Social/DabdabaVoiceStateComponent.h"

#include "Backend/DabdabaBackendJson.h"
#include "Backend/DabdabaServerBackendSubsystem.h"
#include "Core/DabdabaComponentInjection.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Law/DabdabaGameplayHelpers.h"
#include "Net/DabdabaPlayerState.h"
#include "Net/UnrealNetwork.h"
#include "Social/DabdabaVoiceSubsystem.h"

DABDABA_INJECT_COMPONENT(ADabdabaPlayerState, UDabdabaVoiceStateComponent, EDabdabaInjectWhere::Server);

namespace
{
	/** A phone may ask again after this long; asking costs a call to the voice service. */
	constexpr double RoomRequestIntervalS = 20.0;

	TSharedRef<FJsonObject> RoomPayload(const ADabdabaPlayerState& PlayerState)
	{
		const UGameInstance* GameInstance = PlayerState.GetGameInstance();
		const UDabdabaServerBackendSubsystem* Backend = GameInstance ? GameInstance->GetSubsystem<UDabdabaServerBackendSubsystem>() : nullptr;
		const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
		Payload->SetStringField(TEXT("user_id"), PlayerState.GetNakamaUserId());
		Payload->SetStringField(TEXT("server_id"), Backend ? Backend->GetServerId() : FString());
		return Payload;
	}
}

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
	if (!PlayerState || !PlayerState->HasAuthority() || !MayUseVoice(PlayerState->GetProfile()))
	{
		return false;
	}
	ParticipantId = InParticipantId;
	ClientRoomAccess(RoomName, InParticipantId, Credentials);
	return true;
}

void UDabdabaVoiceStateComponent::RevokeRoomAccess()
{
	LeaveOnBackend();
	ParticipantId.Reset();
	ClientRoomAccess(FString(), FString(), FString());
}

void UDabdabaVoiceStateComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	LeaveOnBackend();
	Super::EndPlay(EndPlayReason);
}

void UDabdabaVoiceStateComponent::LeaveOnBackend() const
{
	const ADabdabaPlayerState* PlayerState = Cast<ADabdabaPlayerState>(GetOwner());
	if (PlayerState && PlayerState->HasAuthority() && !ParticipantId.IsEmpty())
	{
		DabdabaGameplay::CallServerRpc(this, TEXT("srv_voice_leave"), RoomPayload(*PlayerState), FDabdabaRpcComplete::CreateLambda([](const FDabdabaRpcResult& Result)
		{
			UE_CLOG(!Result.bOk, LogDabdabaSocial, Warning, TEXT("srv_voice_leave failed: %s"), *Result.Reason);
		}));
	}
}

bool UDabdabaVoiceStateComponent::MayUseVoice(const FDabdabaPlayerProfile& Profile)
{
	return Profile.bVoiceEligible && !Profile.bTextMuted;
}

void UDabdabaVoiceStateComponent::SyncWithProfile()
{
	const ADabdabaPlayerState* PlayerState = Cast<ADabdabaPlayerState>(GetOwner());
	if (PlayerState && PlayerState->HasAuthority() && !ParticipantId.IsEmpty() && !MayUseVoice(PlayerState->GetProfile()))
	{
		RevokeRoomAccess();
	}
}

bool UDabdabaVoiceStateComponent::ServerRequestRoom_Validate()
{
	return true;
}

void UDabdabaVoiceStateComponent::ServerRequestRoom_Implementation()
{
	const ADabdabaPlayerState* PlayerState = Cast<ADabdabaPlayerState>(GetOwner());
	const UWorld* World = GetWorld();
	if (!PlayerState || !World || bRoomRequestPending || World->GetTimeSeconds() - LastRoomRequestS < RoomRequestIntervalS || !MayUseVoice(PlayerState->GetProfile()))
	{
		return;
	}
	int32 Seated = 0;
	if (const AGameStateBase* GameState = World->GetGameState())
	{
		for (const APlayerState* Each : GameState->PlayerArray)
		{
			const UDabdabaVoiceStateComponent* Other = Get(Each);
			Seated += Other && Other != this && !Other->ParticipantId.IsEmpty() ? 1 : 0;
		}
	}
	LastRoomRequestS = World->GetTimeSeconds();
	if (Seated >= RoomSeats)
	{
		UE_LOG(LogDabdabaSocial, Log, TEXT("The voice room is full (%d)"), RoomSeats);
		return;
	}
	bRoomRequestPending = true;
	DabdabaGameplay::CallServerRpc(this, TEXT("srv_voice_join"), RoomPayload(*PlayerState), FDabdabaRpcComplete::CreateWeakLambda(this, [this](const FDabdabaRpcResult& Result)
	{
		bRoomRequestPending = false;
		// The backend checked age, bans and mutes again. A shadow-muted player joins and is silent for everyone else.
		const FString Status = Result.bOk && Result.Payload.IsValid() ? DabdabaBackendJson::GetString(*Result.Payload, TEXT("status")) : Result.Reason;
		if (Status != TEXT("ready"))
		{
			UE_LOG(LogDabdabaSocial, Log, TEXT("No voice room: %s"), *Status);
			return;
		}
		GrantRoomAccess(DabdabaBackendJson::GetString(*Result.Payload, TEXT("room")), DabdabaBackendJson::GetString(*Result.Payload, TEXT("participant_id")),
			DabdabaBackendJson::GetString(*Result.Payload, TEXT("credentials")));
	}));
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
