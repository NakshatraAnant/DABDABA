// Copyright DABDABA. All rights reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "Social/DabdabaSocialTypes.h"

#include "DabdabaVoiceStateComponent.generated.h"

/**
 * One player's voice presence, on ADabdabaPlayerState. The server sets the participant id, and only for an account the
 * backend marked voice_eligible; without it no client can hear or be heard by this player.
 */
UCLASS(ClassGroup = (Dabdaba), meta = (BlueprintSpawnableComponent))
class DABDABA_API UDabdabaVoiceStateComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDabdabaVoiceStateComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	static UDabdabaVoiceStateComponent* Get(const AActor* PlayerState);

	/** Server: gives this player access to a voice room. Refused unless the profile is voice-eligible. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Dabdaba|Voice")
	bool GrantRoomAccess(const FString& RoomName, const FString& InParticipantId, const FString& Credentials);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Dabdaba|Voice")
	void RevokeRoomAccess();

	/** Client: whisper, talk or shout. */
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Dabdaba|Voice")
	void ServerSetMode(EDabdabaVoiceMode NewMode);

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Voice") EDabdabaVoiceMode GetMode() const { return Mode; }
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Voice") const FString& GetParticipantId() const { return ParticipantId; }

protected:
	UFUNCTION(Client, Reliable) void ClientRoomAccess(const FString& RoomName, const FString& InParticipantId, const FString& Credentials);

private:
	UPROPERTY(Replicated) EDabdabaVoiceMode Mode = EDabdabaVoiceMode::Talk;
	UPROPERTY(Replicated) FString ParticipantId;
};
