// Copyright DABDABA. All rights reserved.

#pragma once

#include "Containers/Ticker.h"
#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Social/DabdabaSocialTypes.h"
#include "Social/DabdabaVoiceProvider.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "DabdabaVoiceSubsystem.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDabdabaVoiceStatusChanged, EDabdabaVoiceStatus, Status);

UCLASS()
class DABDABA_API UDabdabaVoiceSave : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY() bool bEnabled = true;
	UPROPERTY() bool bPushToTalk = true;
	UPROPERTY() float Volume = 1.f;
};

/**
 * Proximity voice on the client: whisper 3 m, talk 12 m, shout 30 m, push-to-talk by default (docs/01 "Voice").
 * Voice works only for accounts the backend has verified as 18+ (D-807, D-808). For everyone else the status is
 * NeedsAgeCheck, the microphone is never opened and no voice account is made.
 */
UCLASS()
class DABDABA_API UDabdabaVoiceSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Voice") EDabdabaVoiceStatus GetStatus() const { return Status; }

	/** String-table key that explains the status in plain words. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Voice") static FName GetStatusKey(EDabdabaVoiceStatus InStatus);

	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Voice") void SetPushToTalkHeld(bool bHeld) { bTalkHeld = bHeld; }
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Voice") void SetMode(EDabdabaVoiceMode Mode);
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Voice") void CycleMode();
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Voice") EDabdabaVoiceMode GetMode() const { return LocalMode; }

	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Voice") void SetEnabled(bool bInEnabled);
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Voice") void SetPushToTalk(bool bInPushToTalk);
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Voice") void SetVolume(float InVolume);
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Voice") bool IsEnabled() const { return bEnabled; }
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Voice") bool IsPushToTalk() const { return bPushToTalk; }
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Voice") float GetVolume() const { return Volume; }

	/** True while the local player's talking indicator is lit. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Voice") bool IsTalking() const { return bShowTalking; }

	/** User ids of players currently heard, nearest first (speaker icons). */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Voice") const TArray<FString>& GetAudibleSpeakers() const { return AudibleSpeakers; }

	void SetRoomAccess(const FDabdabaVoiceRoomAccess& Access);

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Voice") FDabdabaVoiceStatusChanged OnStatusChanged;

private:
	bool Tick(float DeltaSeconds);
	bool HasMicrophonePermission() const;
	/** For a verified adult with voice on: asks for the microphone, signs in to the voice service, then asks the city for a room. */
	void SeekRoom(float DeltaSeconds);
	void ApplyDuck(float DeltaSeconds);
	void Persist() const;

	TSharedPtr<IDabdabaVoiceProvider> Provider;
	FTSTicker::FDelegateHandle TickHandle;
	EDabdabaVoiceStatus Status = EDabdabaVoiceStatus::NeedsAgeCheck;
	EDabdabaVoiceMode LocalMode = EDabdabaVoiceMode::Talk;
	TArray<FString> AudibleSpeakers;
	bool bTalkHeld = false;
	bool bMicrophoneAsked = false;
	bool bSigningIn = false;
	float SecondsToNextTry = 0.f;
	bool bShowTalking = false;
	bool bEnabled = true;
	bool bPushToTalk = true;
	float Volume = 1.f;
	double DuckVolume = 1.0;
	bool bDuckApplied = false;
};
