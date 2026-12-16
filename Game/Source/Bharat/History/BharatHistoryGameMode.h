// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "History/BharatHistoryTransmitter.h"
#include "History/BharatHistoryTypes.h"
#include "Rules/HistoryMechanics.h"
#include "Rules/HistoryRules.h"

#include "BharatHistoryGameMode.generated.h"

class ABharatHistoryDetectionVan;
class ABharatHistoryGameState;
class ABharatHistoryMissionPoint;
class ABharatHistoryPoliceCheck;
class UBharatHistoryMissionDefinition;
class UBharatHistoryPlayerComponent;
struct FBharatRpcResult;

/**
 * Runs one history mission on an on-demand session server (docs/05; docs/02 "Networking and servers").
 *
 * - The mission comes from BHARAT_HISTORY_MISSION_ID, which the backend sets when it deploys the server. A command-line
 *   switch or a URL option does the same for a local server.
 * - Every joining player's ticket is checked with srv_history_session_ticket before the connection is accepted.
 * - The event always ends the way it ended in history; players only change how well their own part went.
 * - Civilians, places of worship and sacred figures cannot be damaged; non-violent and witness missions have no weapons.
 */
UCLASS()
class BHARAT_API ABharatHistoryGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ABharatHistoryGameMode();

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

	UFUNCTION(BlueprintPure, Category = "Bharat|History")
	UBharatHistoryMissionDefinition* GetMission() const { return Mission; }

	// ---- Player requests (from UBharatHistoryPlayerComponent); each one is validated here ----------------------

	void HandleInteract(UBharatHistoryPlayerComponent& Player, AActor& Target);
	void HandleSetOnAir(UBharatHistoryPlayerComponent& Player, bool bOn);
	void HandleChooseSide(UBharatHistoryPlayerComponent& Player, FName SideId);
	void HandleQuiz(UBharatHistoryPlayerComponent& Player, const TArray<int32>& Answers);

	/** Combat reports a defeated enemy through UBharatHistorySubsystem::ReportEnemyDefeated. */
	void HandleEnemyDefeated(AActor* Enemy);

	/** Level scripts raise mission-specific failures here (navigation_off_course, nonviolence_broken, ...). */
	UFUNCTION(BlueprintCallable, Category = "Bharat|History")
	void TriggerFail(FName Trigger);

	/** Adds progress to an active objective. Used by level scripts and the debug command. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|History")
	void AddObjectiveProgress(FName ObjectiveId, int32 Amount = 1);

	UFUNCTION(BlueprintPure, Category = "Bharat|History")
	TArray<FName> GetActiveObjectives() const;

private:
	struct FCheckpointSave
	{
		FName Id;
		FName SpawnPoint;
		std::vector<bharat::rules::history::EObjectiveState> Graph;
		TMap<FName, int32> Progress;
		TSet<FName> FailedOptional;
		/** Carried items by backend user id. */
		TMap<FString, TArray<FName>> Items;
		TSet<TWeakObjectPtr<ABharatHistoryMissionPoint>> Consumed;
		ABharatHistoryTransmitter::FSaved Radio;
		bool bHasRadio = false;
	};

	ABharatHistoryGameState* GetHistoryState() const;
	TArray<UBharatHistoryPlayerComponent*> GetPlayers() const;
	UBharatHistoryPlayerComponent* FindPlayer(const AController* Controller) const;
	UBharatHistoryPlayerComponent* FindTrunkCarrier() const;

	void ProtectActor(AActor* Actor) const;
	void GiveLoadout(UBharatHistoryPlayerComponent& Player, FName SideId);
	void ApplyWeapons(const UBharatHistoryPlayerComponent& Player) const;

	void TickLobby();
	void TickObjectives(float DeltaSeconds);
	void TickPresence(const FBharatHistoryObjective& Objective, float DeltaSeconds);
	void TickEscort(const FBharatHistoryObjective& Objective);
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

	void FinishPlayer(UBharatHistoryPlayerComponent& Player);
	void HandleCompleteResult(const FBharatRpcResult& Result, TWeakObjectPtr<UBharatHistoryPlayerComponent> Player);
	bharat::rules::history::FMissionResult GetResult() const;

	bool IsObjectiveActive(const FBharatHistoryObjective& Objective) const;
	const FBharatHistoryObjective* FindActiveBroadcast() const;
	APawn* FindEscorted(FName ObjectiveId) const;
	bool IsInReach(const UBharatHistoryPlayerComponent& Player, const AActor& Target) const;

	UPROPERTY(Transient)
	TObjectPtr<UBharatHistoryMissionDefinition> Mission;

	UPROPERTY(Transient)
	TObjectPtr<ABharatHistoryTransmitter> Transmitter;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ABharatHistoryDetectionVan>> Vans;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ABharatHistoryPoliceCheck>> Checks;

	/** The player at the dial. Only one at a time. */
	TWeakObjectPtr<UBharatHistoryPlayerComponent> Operator;

	FString SessionId;
	/** Tickets the backend confirmed, by ticket. */
	TMap<FString, FBharatHistoryTicketInfo> ValidTickets;
	/** Mission items of the last player to drop out, waiting for someone to come back. */
	TArray<FName> OrphanItems;

	bharat::rules::history::FObjectiveGraph Graph;
	bharat::rules::history::FRadioConfig RadioConfig;
	bharat::rules::history::FDirectionFindingConfig VanConfig;
	bharat::rules::history::FStealthConfig StealthConfig;
	std::vector<bharat::rules::history::FBearing> Bearings;
	bharat::rules::history::FFixEstimate LastFix;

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
	FRandomStream Random;
	FDelegateHandle ActorSpawnedHandle;
};
