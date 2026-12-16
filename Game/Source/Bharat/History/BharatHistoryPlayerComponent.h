// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "History/BharatHistoryTypes.h"

#include "BharatHistoryPlayerComponent.generated.h"

class ABharatHistoryGameMode;
class ABharatHistoryTransmitter;
class APawn;
class APlayerController;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBharatHistoryLinePlayed, const FBharatHistoryDialogueLine&, Line);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBharatHistoryNotice, const FText&, Message);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FBharatHistoryPlayerChanged);

/**
 * One player's part in a history session, on the player controller. ABharatHistoryGameMode adds it on the session
 * server. Clients only send requests; the game mode decides every result.
 */
UCLASS(ClassGroup = (Bharat), meta = (BlueprintSpawnableComponent))
class BHARAT_API UBharatHistoryPlayerComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBharatHistoryPlayerComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// ---- Requests from the owning client -----------------------------------------------------------------------

	/** Use a mission point or the transmitter in reach. */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Bharat|History") void ServerInteract(AActor* Target);
	/** Dial movement in metres of wavelength per second; the server clamps it. */
	UFUNCTION(Server, Unreliable, BlueprintCallable, Category = "Bharat|History") void ServerSetDialInput(float MetresPerSecond);
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Bharat|History") void ServerSetOnAir(bool bOn);
	/** Only before the mission starts, and only a playable side. */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Bharat|History") void ServerChooseSide(FName NewSideId);
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Bharat|History") void ServerSetReady();
	/** Chosen option per question. Graded on the server, once. */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Bharat|History") void ServerSubmitQuiz(const TArray<int32>& Answers);

	// ---- Results from the server -------------------------------------------------------------------------------

	UFUNCTION(Client, Reliable) void ClientPlayLine(FName LineId);
	UFUNCTION(Client, Reliable) void ClientNotice(const FText& Message);
	UFUNCTION(Client, Reliable) void ClientMissionCompleted(const FBharatHistoryCompletion& Completion);
	UFUNCTION(Client, Reliable) void ClientReturnToCity();

	/** Owning client: back to the spot in the city the player left from. Allowed at any time. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|History") void ReturnToCity();

	UPROPERTY(BlueprintAssignable, Category = "Bharat|History") FBharatHistoryLinePlayed OnLinePlayed;
	UPROPERTY(BlueprintAssignable, Category = "Bharat|History") FBharatHistoryNotice OnNotice;
	UPROPERTY(BlueprintAssignable, Category = "Bharat|History") FBharatHistoryPlayerChanged OnPlayerStateChanged;

	UFUNCTION(BlueprintPure, Category = "Bharat|History") FName GetSideId() const { return SideId; }
	UFUNCTION(BlueprintPure, Category = "Bharat|History") TArray<FName> GetClothing() const { return Clothing; }
	UFUNCTION(BlueprintPure, Category = "Bharat|History") TArray<FName> GetCarriedItems() const { return CarriedItems; }
	UFUNCTION(BlueprintPure, Category = "Bharat|History") bool AreWeaponsEnabled() const { return bWeaponsEnabled; }
	UFUNCTION(BlueprintPure, Category = "Bharat|History") float GetSuspicion() const { return Suspicion; }

	// ---- Server state, used by the game mode -------------------------------------------------------------------

	APawn* GetPawn() const;
	APlayerController* GetController() const;
	void SetSide(FName InSideId, const TArray<FName>& InClothing, bool bInWeaponsEnabled);
	void SetCarriedItems(const TArray<FName>& Items);
	void AddItem(FName ItemId);
	bool RemoveItem(FName ItemId);
	bool HasItem(FName ItemId) const { return CarriedItems.Contains(ItemId); }
	void SetSuspicion(float Value);
	int32 CountContraband(const FBharatHistoryMechanics& Mechanics) const;
	/** The best container carried hides everything the player has. */
	float GetConcealment(const FBharatHistoryMechanics& Mechanics) const;

	/** Backend user id from the validated ticket. Empty only in a local editor playtest. */
	FString UserId;
	float DialInput = 0.f;
	bool bReady = false;
	bool bQuizDone = false;
	bool bQuizPassed = false;
	int32 CompleteAttempts = 0;

protected:
	UFUNCTION() void OnRep_Player();

	ABharatHistoryGameMode* GetGameMode() const;

	UPROPERTY(ReplicatedUsing = OnRep_Player) FName SideId;
	UPROPERTY(ReplicatedUsing = OnRep_Player) TArray<FName> Clothing;
	UPROPERTY(ReplicatedUsing = OnRep_Player) TArray<FName> CarriedItems;
	UPROPERTY(ReplicatedUsing = OnRep_Player) bool bWeaponsEnabled = false;
	UPROPERTY(ReplicatedUsing = OnRep_Player) float Suspicion = 0.f;
};
