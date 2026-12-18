// Copyright [Working title]. All rights reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "Social/BharatSocialTypes.h"

#include "BharatVoiceStateComponent.generated.h"

/**
 * One player's voice presence, on ABharatPlayerState. The server sets the participant id, and only for an account the
 * backend marked voice_eligible; without it no client can hear or be heard by this player.
 */
UCLASS(ClassGroup = (Bharat), meta = (BlueprintSpawnableComponent))
class BHARAT_API UBharatVoiceStateComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBharatVoiceStateComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	static UBharatVoiceStateComponent* Get(const AActor* PlayerState);

	/** Server: gives this player access to a voice room. Refused unless the profile is voice-eligible. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Bharat|Voice")
	bool GrantRoomAccess(const FString& RoomName, const FString& InParticipantId, const FString& Credentials);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Bharat|Voice")
	void RevokeRoomAccess();

	/** Client: whisper, talk or shout. */
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Bharat|Voice")
	void ServerSetMode(EBharatVoiceMode NewMode);

	UFUNCTION(BlueprintPure, Category = "Bharat|Voice") EBharatVoiceMode GetMode() const { return Mode; }
	UFUNCTION(BlueprintPure, Category = "Bharat|Voice") const FString& GetParticipantId() const { return ParticipantId; }

protected:
	UFUNCTION(Client, Reliable) void ClientRoomAccess(const FString& RoomName, const FString& InParticipantId, const FString& Credentials);

private:
	UPROPERTY(Replicated) EBharatVoiceMode Mode = EBharatVoiceMode::Talk;
	UPROPERTY(Replicated) FString ParticipantId;
};
