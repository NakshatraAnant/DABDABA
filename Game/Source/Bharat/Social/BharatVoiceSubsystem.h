// Copyright [Working title]. All rights reserved.

#pragma once

#include "Containers/Ticker.h"
#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Social/BharatSocialTypes.h"
#include "Social/BharatVoiceProvider.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "BharatVoiceSubsystem.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBharatVoiceStatusChanged, EBharatVoiceStatus, Status);

UCLASS()
class BHARAT_API UBharatVoiceSave : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY() bool bEnabled = true;
	UPROPERTY() bool bPushToTalk = true;
	UPROPERTY() float Volume = 1.f;
};

/**
 * Proximity voice on the client: whisper 3 m, talk 12 m, shout 30 m, push-to-talk by default (docs/01 "Voice").
 * Voice works only for accounts the backend marked voice_eligible. No trusted proof of age exists yet (D-223), so
 * today the status is NeedsAgeCheck for everyone and the microphone is never opened.
 */
UCLASS()
class BHARAT_API UBharatVoiceSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintPure, Category = "Bharat|Voice") EBharatVoiceStatus GetStatus() const { return Status; }

	/** String-table key that explains the status in plain words. */
	UFUNCTION(BlueprintPure, Category = "Bharat|Voice") static FName GetStatusKey(EBharatVoiceStatus InStatus);

	UFUNCTION(BlueprintCallable, Category = "Bharat|Voice") void SetPushToTalkHeld(bool bHeld) { bTalkHeld = bHeld; }
	UFUNCTION(BlueprintCallable, Category = "Bharat|Voice") void SetMode(EBharatVoiceMode Mode);
	UFUNCTION(BlueprintCallable, Category = "Bharat|Voice") void CycleMode();
	UFUNCTION(BlueprintPure, Category = "Bharat|Voice") EBharatVoiceMode GetMode() const { return LocalMode; }

	UFUNCTION(BlueprintCallable, Category = "Bharat|Voice") void SetEnabled(bool bInEnabled);
	UFUNCTION(BlueprintCallable, Category = "Bharat|Voice") void SetPushToTalk(bool bInPushToTalk);
	UFUNCTION(BlueprintCallable, Category = "Bharat|Voice") void SetVolume(float InVolume);
	UFUNCTION(BlueprintPure, Category = "Bharat|Voice") bool IsEnabled() const { return bEnabled; }
	UFUNCTION(BlueprintPure, Category = "Bharat|Voice") bool IsPushToTalk() const { return bPushToTalk; }
	UFUNCTION(BlueprintPure, Category = "Bharat|Voice") float GetVolume() const { return Volume; }

	/** True while the local player's talking indicator is lit. */
	UFUNCTION(BlueprintPure, Category = "Bharat|Voice") bool IsTalking() const { return bShowTalking; }

	/** User ids of players currently heard, nearest first (speaker icons). */
	UFUNCTION(BlueprintPure, Category = "Bharat|Voice") const TArray<FString>& GetAudibleSpeakers() const { return AudibleSpeakers; }

	void SetRoomAccess(const FBharatVoiceRoomAccess& Access);

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Voice") FBharatVoiceStatusChanged OnStatusChanged;

private:
	bool Tick(float DeltaSeconds);
	bool HasMicrophonePermission() const;
	void ApplyDuck(float DeltaSeconds);
	void Persist() const;

	TSharedPtr<IBharatVoiceProvider> Provider;
	FTSTicker::FDelegateHandle TickHandle;
	EBharatVoiceStatus Status = EBharatVoiceStatus::NeedsAgeCheck;
	EBharatVoiceMode LocalMode = EBharatVoiceMode::Talk;
	TArray<FString> AudibleSpeakers;
	bool bTalkHeld = false;
	bool bShowTalking = false;
	bool bEnabled = true;
	bool bPushToTalk = true;
	float Volume = 1.f;
	double DuckVolume = 1.0;
	bool bDuckApplied = false;
};
