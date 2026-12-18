// Copyright Bharat project. All rights reserved.

#pragma once

#include "Backend/BharatBackendJson.h"
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"

#include "BharatGameMode.generated.h"

class ABharatCharacter;
class ABharatPlayerState;
class FJsonObject;

/** Where a joining character appears. */
UENUM(BlueprintType)
enum class EBharatSpawnPlace : uint8
{
	Station,
	Hospital,
	LastPosition,
	Home
};

/** A player finished joining: pawn spawned, state loaded. Law (open jail records), jobs and UI listen to it. */
DECLARE_MULTICAST_DELEGATE_TwoParams(FBharatPlayerReady, ABharatCharacter* /*Character*/, const TSharedPtr<FJsonObject>& /*SessionPayload*/);

/**
 * City game mode. A connection is accepted only after srv_session_validate confirms it; the check runs in
 * PreLoginAsync, so the server never blocks. History sessions run ABharatHistoryGameMode (History/) instead.
 */
UCLASS()
class BHARAT_API ABharatGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ABharatGameMode();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void PreLoginAsync(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, const FOnPreLoginCompleteDelegate& OnComplete) override;
	virtual FString InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal = TEXT("")) override;
	virtual void HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer) override;

	/** Server: puts the player's character in a hospital bed, treats it and sends the bill. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|GameMode")
	void RespawnAtHospital(AController* Controller);

	/** Server: removes a player whose moves were impossible too often. */
	void HandleMovementViolation(AController* Controller, float Score, int32 Violations);

	/** Server: saves position, needs, injuries, skills, reputation, XP and outfit now. */
	void SaveCharacter(const ABharatCharacter* Character);

	/** Builds the srv_character_save state object. */
	static TSharedRef<FJsonObject> BuildCharacterState(const ABharatCharacter& Character, const ABharatPlayerState& PlayerState);

	/**
	 * Spawn rule: a new character at the station; a collapsed one in hospital; back from a flashback at the last
	 * position; otherwise home if there is one, else the last position, else the station.
	 */
	static EBharatSpawnPlace DecideSpawnPlace(const FBharatSessionValidation& Validation, bool bReturningFromHistory);

	/** Player-facing sentence for a backend refusal reason. */
	static FText DescribeRefusal(const FString& Reason);

	FBharatPlayerReady OnPlayerReady;

private:
	struct FPendingJoin
	{
		FBharatSessionValidation Validation;
		TSharedPtr<FJsonObject> Payload;
		double ExpiresAt = 0.0;
	};

	static FString JoinKey(const FString& Options);
	bool AllowsUnvalidatedJoin() const;
	void FinishValidation(const FString& Key, const FString& Error, FPendingJoin&& Join, const FOnPreLoginCompleteDelegate& OnComplete);
	AActor* FindStart(FName Tag) const;
	bool FindSpawnTransform(const FPendingJoin& Join, EBharatSpawnPlace& InOutPlace, FTransform& OutTransform) const;
	void LoadCharacter(ABharatCharacter& Character, ABharatPlayerState& PlayerState, const FPendingJoin& Join) const;
	void TakeOverFromOldConnection(FPendingJoin& Join, const APlayerController* NewPlayer);
	void Kick(AController* Controller, const FText& Reason) const;
	void SaveAll();
	void SendHeartbeats();
	/** Asks Nakama for kicks, bans and mutes of the players on this server. */
	void PollModeration();

	/** Accepted connections waiting for InitNewPlayer, by join key. */
	TMap<FString, FPendingJoin> Accepted;

	/** Joined players whose pawn is still to be spawned. */
	TMap<TWeakObjectPtr<APlayerController>, FPendingJoin> Joining;

	/** Return-from-history flag of the join URL. */
	TSet<TWeakObjectPtr<APlayerController>> ReturningPlayers;

	FTimerHandle SaveTimer;
	FTimerHandle HeartbeatTimer;
	FTimerHandle ModerationTimer;
};
