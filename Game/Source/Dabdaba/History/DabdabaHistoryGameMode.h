// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "History/DabdabaHistoryTransmitter.h"
#include "History/DabdabaHistoryTypes.h"
#include "Rules/HistoryMechanics.h"
#include "Rules/HistoryRules.h"

#include "DabdabaHistoryGameMode.generated.h"

class ADabdabaHistoryDetectionVan;
class ADabdabaHistoryGameState;
class ADabdabaHistoryMissionPoint;
class ADabdabaHistoryPoliceCheck;
class UDabdabaHistoryMissionDefinition;
class UDabdabaHistoryPlayerComponent;
struct FDabdabaRpcResult;

/**
 * Runs one history mission on an on-demand session server (docs/05; docs/02 "Networking and servers").
 *
 * - The mission comes from DABDABA_HISTORY_MISSION_ID, which the backend sets when it deploys the server. A command-line
 *   switch or a URL option does the same for a local server.
 * - Every joining player's ticket is checked with srv_history_session_ticket before the connection is accepted.
 * - The event always ends the way it ended in history; players only change how well their own part went.
 * - Civilians, places of worship and sacred figures cannot be damaged; non-violent and witness missions have no weapons.
 */
UCLASS()
class DABDABA_API ADabdabaHistoryGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ADabdabaHistoryGameMode();

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void InitGameState() override;
	virtual void StartPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void PreLoginAsync(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, const FOnPreLoginCompleteDelegate& OnComplete) override;
	virtual FString InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal = TEXT("")) override;
	virtual void Logout(AController* Exiting) override;
	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;
	virtual void FinishRestartPlayer(AController* NewPlayer, const FRotator& StartRotation) override;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|History")
	UDabdabaHistoryMissionDefinition* GetMission() const { return Mission; }

	// ---- Player requests (from UDabdabaHistoryPlayerComponent); each one is validated here ----------------------

	void HandleInteract(UDabdabaHistoryPlayerComponent& Player, AActor& Target);
	void HandleSetOnAir(UDabdabaHistoryPlayerComponent& Player, bool bOn);
	void HandleChooseSide(UDabdabaHistoryPlayerComponent& Player, FName SideId);
	void HandleQuiz(UDabdabaHistoryPlayerComponent& Player, const TArray<int32>& Answers);

	/** Combat reports a defeated enemy through UDabdabaHistorySubsystem::ReportEnemyDefeated. */
	void HandleEnemyDefeated(AActor* Enemy);

	/** Level scripts raise mission-specific failures here (navigation_off_course, nonviolence_broken, ...). */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|History")
	void TriggerFail(FName Trigger);

	/** Adds progress to an active objective. Used by level scripts and the debug command. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|History")
	void AddObjectiveProgress(FName ObjectiveId, int32 Amount = 1);

	UFUNCTION(BlueprintPure, Category = "Dabdaba|History")
	TArray<FName> GetActiveObjectives() const;

private:
	struct FCheckpointSave
	{
		FName Id;
		FName SpawnPoint;
		std::vector<dabdaba::rules::history::EObjectiveState> Graph;
		TMap<FName, int32> Progress;
		TSet<FName> FailedOptional;
		/** Carried items by backend user id. */
		TMap<FString, TArray<FName>> Items;
		TSet<TWeakObjectPtr<ADabdabaHistoryMissionPoint>> Consumed;
		ADabdabaHistoryTransmitter::FSaved Radio;
		bool bHasRadio = false;
	};

	ADabdabaHistoryGameState* GetHistoryState() const;
	TArray<UDabdabaHistoryPlayerComponent*> GetPlayers() const;
	UDabdabaHistoryPlayerComponent* FindPlayer(const AController* Controller) const;
	UDabdabaHistoryPlayerComponent* FindTrunkCarrier() const;

	void ProtectActor(AActor* Actor) const;
	void GiveLoadout(UDabdabaHistoryPlayerComponent& Player, FName SideId);
	void ApplyWeapons(const UDabdabaHistoryPlayerComponent& Player) const;
	/** The hero at the site today, or this family's ancestor in the past. */
	void ApplyLook(const UDabdabaHistoryPlayerComponent& Player) const;
	/** Clothes, weapons and faces follow the running objective. */
	void RefreshPlayers();

	void TickLobby();
	void TickObjectives(float DeltaSeconds);
	void TickPresence(const FDabdabaHistoryObjective& Objective, float DeltaSeconds);
	void TickEscort(const FDabdabaHistoryObjective& Objective);
	void TickBroadcast(float DeltaSeconds);
	void TickPolice(float DeltaSeconds);
	void TickVans(float DeltaSeconds);
	void TickDebrief();
	void TickShutdown(float DeltaSeconds);

	void StartMission();
	void CompleteObjective(FName ObjectiveId);
	void ActivateNewObjectives();
	void SaveCheckpoint(FName Id, FName SpawnPoint);
	void RestartFromCheckpoint();
	void PublishObjectives();
	void PlayLine(FName LineId);

	void FinishPlayer(UDabdabaHistoryPlayerComponent& Player);
	void HandleCompleteResult(const FDabdabaRpcResult& Result, TWeakObjectPtr<UDabdabaHistoryPlayerComponent> Player);
	dabdaba::rules::history::FMissionResult GetResult() const;

	bool IsObjectiveActive(const FDabdabaHistoryObjective& Objective) const;
	const FDabdabaHistoryObjective* FindActiveBroadcast() const;
	APawn* FindEscorted(FName ObjectiveId) const;
	bool IsInReach(const UDabdabaHistoryPlayerComponent& Player, const AActor& Target) const;

	UPROPERTY(Transient)
	TObjectPtr<UDabdabaHistoryMissionDefinition> Mission;

	UPROPERTY(Transient)
	TObjectPtr<ADabdabaHistoryTransmitter> Transmitter;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ADabdabaHistoryDetectionVan>> Vans;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ADabdabaHistoryPoliceCheck>> Checks;

	/** The player at the dial. Only one at a time. */
	TWeakObjectPtr<UDabdabaHistoryPlayerComponent> Operator;

	FString SessionId;
	/** Tickets the backend confirmed, by ticket. */
	TMap<FString, FDabdabaHistoryTicketInfo> ValidTickets;
	/** Mission items of the last player to drop out, waiting for someone to come back. */
	TArray<FName> OrphanItems;

	dabdaba::rules::history::FObjectiveGraph Graph;
	dabdaba::rules::history::FRadioConfig RadioConfig;
	dabdaba::rules::history::FDirectionFindingConfig VanConfig;
	dabdaba::rules::history::FStealthConfig StealthConfig;
	std::vector<dabdaba::rules::history::FBearing> Bearings;
	dabdaba::rules::history::FFixEstimate LastFix;

	TMap<FName, int32> Progress;
	/** Seconds players have held a witness, defend or capture objective. */
	TMap<FName, float> Held;
	/** Seconds a defend point has stood empty. */
	TMap<FName, float> Abandoned;
	TMap<FName, double> ActivatedAt;
	TSet<FName> FailedOptional;
	TSet<FName> Announced;
	TSet<FName> FailLines;
	FCheckpointSave Checkpoint;

	int32 CheckpointCount = 0;
	int32 CheckpointRestarts = 0;
	int32 Detections = 0;
	double BearingTimer = 0.0;
	double NextEscortMove = 0.0;
	float PhaseSeconds = 0.f;
	float EmptyServerSeconds = 0.f;
	bool bHadPlayers = false;
	bool bPresentDay = false;
	bool bUnarmed = false;
	FRandomStream Random;
	FDelegateHandle ActorSpawnedHandle;
};
