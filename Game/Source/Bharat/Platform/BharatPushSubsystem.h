// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "BharatPushSubsystem.generated.h"

UCLASS()
class BHARAT_API UBharatPushSave : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY() bool bEnabled = false;
	UPROPERTY() bool bAsked = false;
	UPROPERTY() TArray<FString> Topics;
};

/**
 * Opt-in push notifications (Firebase Cloud Messaging topics, no per-player targeting). Off until the player turns
 * it on; the game asks once, after the first evening event, never on first launch. Topics are coarse ("events",
 * "season", "store") so nothing personal is sent.
 */
UCLASS()
class BHARAT_API UBharatPushSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	UFUNCTION(BlueprintCallable, Category = "Bharat|Push")
	void SetPushEnabled(bool bEnabled);

	UFUNCTION(BlueprintPure, Category = "Bharat|Push")
	bool IsPushEnabled() const { return bEnabled; }

	/** Turns one topic on or off (Settings > Notifications). Unknown topics are ignored. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Push")
	void SetTopic(const FString& Topic, bool bOn);

	UFUNCTION(BlueprintPure, Category = "Bharat|Push")
	bool IsTopicOn(const FString& Topic) const { return Topics.Contains(Topic); }

	/** True once: when the opt-in question may be shown (asked never, not enabled). */
	UFUNCTION(BlueprintPure, Category = "Bharat|Push")
	bool ShouldOfferOptIn() const { return !bAsked && !bEnabled; }

	UFUNCTION(BlueprintCallable, Category = "Bharat|Push")
	void MarkOptInOffered();

	static const TArray<FString>& KnownTopics();

private:
	void Apply() const;
	void Persist() const;

	bool bEnabled = false;
	bool bAsked = false;
	TArray<FString> Topics;
};
