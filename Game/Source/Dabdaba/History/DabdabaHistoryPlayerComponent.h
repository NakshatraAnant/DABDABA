// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/TimerHandle.h"
#include "History/DabdabaHistoryTypes.h"

#include "DabdabaHistoryPlayerComponent.generated.h"

class ADabdabaHistoryGameMode;
class ADabdabaHistoryTransmitter;
class APawn;
class APlayerController;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDabdabaHistoryLinePlayed, const FDabdabaHistoryDialogueLine&, Line);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDabdabaHistoryNotice, const FText&, Message);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FDabdabaHistoryPlayerChanged);

/**
 * One player's part in a history session, on the player controller. ADabdabaHistoryGameMode adds it on the session
 * server. Clients only send requests; the game mode decides every result.
 */
UCLASS(ClassGroup = (Dabdaba), meta = (BlueprintSpawnableComponent))
class DABDABA_API UDabdabaHistoryPlayerComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDabdabaHistoryPlayerComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// ---- Requests from the owning client -----------------------------------------------------------------------

	/** Use a mission point or the transmitter in reach. */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Dabdaba|History") void ServerInteract(AActor* Target);
	/** Dial movement in metres of wavelength per second; the server clamps it. */
	UFUNCTION(Server, Unreliable, BlueprintCallable, Category = "Dabdaba|History") void ServerSetDialInput(float MetresPerSecond);
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Dabdaba|History") void ServerSetOnAir(bool bOn);
	/** Only before the mission starts, and only a playable side. */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Dabdaba|History") void ServerChooseSide(FName NewSideId);
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Dabdaba|History") void ServerSetReady();
	/** Chosen option per question. Graded on the server, once. */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Dabdaba|History") void ServerSubmitQuiz(const TArray<int32>& Answers);

	// ---- Results from the server -------------------------------------------------------------------------------

	UFUNCTION(Client, Reliable) void ClientPlayLine(FName LineId);
	UFUNCTION(Client, Reliable) void ClientNotice(const FText& Message);
	UFUNCTION(Client, Reliable) void ClientMissionCompleted(const FDabdabaHistoryCompletion& Completion);
	UFUNCTION(Client, Reliable) void ClientReturnToCity();

	/** A line in the player's language, with the Hindi grammar of whoever they are at that moment and their own name. */
	FText GetLineText(const FDabdabaHistoryDialogueLine& Line) const;

	/** Owning client: back to the spot in the city the player left from. Allowed at any time. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|History") void ReturnToCity();

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|History") FDabdabaHistoryLinePlayed OnLinePlayed;
	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|History") FDabdabaHistoryNotice OnNotice;
	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|History") FDabdabaHistoryPlayerChanged OnPlayerStateChanged;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|History") FName GetSideId() const { return SideId; }
	UFUNCTION(BlueprintPure, Category = "Dabdaba|History") TArray<FName> GetClothing() const { return Clothing; }
	UFUNCTION(BlueprintPure, Category = "Dabdaba|History") TArray<FName> GetCarriedItems() const { return CarriedItems; }
	UFUNCTION(BlueprintPure, Category = "Dabdaba|History") bool AreWeaponsEnabled() const { return bWeaponsEnabled; }
	UFUNCTION(BlueprintPure, Category = "Dabdaba|History") float GetSuspicion() const { return Suspicion; }

	// ---- Server state, used by the game mode -------------------------------------------------------------------

	APawn* GetPawn() const;
	APlayerController* GetController() const;
	void SetSide(FName InSideId, const TArray<FName>& InClothing, bool bInWeaponsEnabled);
	void SetCarriedItems(const TArray<FName>& Items);
	void AddItem(FName ItemId);
	bool RemoveItem(FName ItemId);
	bool HasItem(FName ItemId) const { return CarriedItems.Contains(ItemId); }
	void SetSuspicion(float Value);
	int32 CountContraband(const FDabdabaHistoryMechanics& Mechanics) const;
	/** The best container carried hides everything the player has. */
	float GetConcealment(const FDabdabaHistoryMechanics& Mechanics) const;

	/** Backend user id from the validated ticket. Empty only in a local editor playtest. */
	FString UserId;
	/** The hero's saved look from the validated ticket. */
	TSharedPtr<class FJsonObject> HeroLook;
	void SetHeroName(const FString& Name) { HeroName = Name; }
	float DialInput = 0.f;
	bool bReady = false;
	bool bQuizDone = false;
	bool bQuizPassed = false;
	int32 CompleteAttempts = 0;

protected:
	UFUNCTION() void OnRep_Player();

	ADabdabaHistoryGameMode* GetGameMode() const;
	const class UDabdabaHistoryMissionDefinition* GetMission() const;
	/** Owning client: lines wait for each other, so two people never speak at once. */
	void PlayNextLine();

	TArray<FName> LineQueue;
	FTimerHandle LineTimer;
	bool bLullabyPlayed = false;

	UPROPERTY(Replicated) FString HeroName;

	UPROPERTY(ReplicatedUsing = OnRep_Player) FName SideId;
	UPROPERTY(ReplicatedUsing = OnRep_Player) TArray<FName> Clothing;
	UPROPERTY(ReplicatedUsing = OnRep_Player) TArray<FName> CarriedItems;
	UPROPERTY(ReplicatedUsing = OnRep_Player) bool bWeaponsEnabled = false;
	UPROPERTY(ReplicatedUsing = OnRep_Player) float Suspicion = 0.f;
};
