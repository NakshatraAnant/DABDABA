// Copyright Dabdaba project. All rights reserved.

#pragma once

#include "Backend/DabdabaBackendJson.h"
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"

#include "DabdabaGameMode.generated.h"

class ADabdabaCharacter;
class ADabdabaPlayerState;
class FJsonObject;

/** Where a joining character appears. */
UENUM(BlueprintType)
enum class EDabdabaSpawnPlace : uint8
{
	Station,
	Hospital,
	LastPosition,
	Home
};

/** A player finished joining: pawn spawned, state loaded. Law (open jail records), jobs and UI listen to it. */
DECLARE_MULTICAST_DELEGATE_TwoParams(FDabdabaPlayerReady, ADabdabaCharacter* /*Character*/, const TSharedPtr<FJsonObject>& /*SessionPayload*/);

/**
 * City game mode. A connection is accepted only after srv_session_validate confirms it; the check runs in
 * PreLoginAsync, so the server never blocks. History sessions run ADabdabaHistoryGameMode (History/) instead.
 */
UCLASS()
class DABDABA_API ADabdabaGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ADabdabaGameMode();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void PreLoginAsync(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, const FOnPreLoginCompleteDelegate& OnComplete) override;
	virtual FString InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal = TEXT("")) override;
	virtual void HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer) override;

	/** Server: puts the player's character in a hospital bed, treats it and sends the bill. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|GameMode")
	void RespawnAtHospital(AController* Controller);

	/** Server: removes a player whose moves were impossible too often. */
	void HandleMovementViolation(AController* Controller, float Score, int32 Violations);

	/** Server: saves position, needs, injuries, skills, reputation, XP and outfit now. */
	void SaveCharacter(const ADabdabaCharacter* Character);

	/** Builds the srv_character_save state object. */
	static TSharedRef<FJsonObject> BuildCharacterState(const ADabdabaCharacter& Character, const ADabdabaPlayerState& PlayerState);

	/**
	 * Spawn rule: a new character at the station; a collapsed one in hospital; back from a flashback at the last
	 * position; otherwise home if there is one, else the last position, else the station.
	 */
	static EDabdabaSpawnPlace DecideSpawnPlace(const FDabdabaSessionValidation& Validation, bool bReturningFromHistory);

	/** Player-facing sentence for a backend refusal reason. */
	static FText DescribeRefusal(const FString& Reason);

	FDabdabaPlayerReady OnPlayerReady;

private:
	struct FPendingJoin
	{
		FDabdabaSessionValidation Validation;
		TSharedPtr<FJsonObject> Payload;
		double ExpiresAt = 0.0;
	};

	static FString JoinKey(const FString& Options);
	bool AllowsUnvalidatedJoin() const;
	void FinishValidation(const FString& Key, const FString& Error, FPendingJoin&& Join, const FOnPreLoginCompleteDelegate& OnComplete);
	AActor* FindStart(FName Tag) const;
	bool FindSpawnTransform(const FPendingJoin& Join, EDabdabaSpawnPlace& InOutPlace, FTransform& OutTransform) const;
	void LoadCharacter(ADabdabaCharacter& Character, ADabdabaPlayerState& PlayerState, const FPendingJoin& Join) const;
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
