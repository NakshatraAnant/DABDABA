// Copyright [Working title]. All rights reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Rules/EmoteRules.h"

#include <set>
#include <string>
#include <vector>

#include "BharatEmoteComponent.generated.h"

class UAnimMontage;

UCLASS()
class BHARAT_API UBharatEmoteSave : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY() TArray<FString> Loadout;
};

/**
 * Plays emotes on ABharatCharacter. The server checks that the character can move freely and the spam guard, then
 * plays it for everyone nearby. Ownership of shop emotes changes looks only, so the owning client checks it against
 * its inventory (D-607).
 */
UCLASS(ClassGroup = (Bharat), meta = (BlueprintSpawnableComponent))
class BHARAT_API UBharatEmoteComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBharatEmoteComponent();

	virtual void BeginPlay() override;

	/** Plays an emote if rules allow. Returns false (with a string-table key) otherwise. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Emotes")
	bool PlayEmote(FName EmoteId, FName& OutReasonKey);

	UFUNCTION(BlueprintCallable, Category = "Bharat|Emotes")
	void StopEmote();

	/** 40 slots; empty names are empty slots. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Emotes")
	TArray<FString> GetLoadout() const;

	UFUNCTION(BlueprintCallable, Category = "Bharat|Emotes")
	bool SetLoadoutSlot(int32 Slot, FName EmoteId);

	static std::vector<bharat::rules::FEmoteDef> LoadDefs(const UObject* WorldContext);

protected:
	UFUNCTION(Server, Reliable, WithValidation) void ServerPlayEmote(FName EmoteId);
	UFUNCTION(Server, Reliable, WithValidation) void ServerStopEmote();
	UFUNCTION(NetMulticast, Unreliable) void MulticastPlayEmote(FName EmoteId);
	UFUNCTION(NetMulticast, Unreliable) void MulticastStopEmote();

private:
	bharat::rules::FEmoteContext MakeContext() const;
	std::set<std::string> GetOwnedCosmetics() const;
	void PlayMontage(UAnimMontage* Montage);

	double LastStartSeconds = -1000.0;
	TArray<FString> Loadout;
	FName Playing;
	TWeakObjectPtr<UAnimMontage> PlayingMontage;
};
