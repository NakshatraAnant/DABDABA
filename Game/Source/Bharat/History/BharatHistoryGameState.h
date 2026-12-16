// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "History/BharatHistoryTypes.h"

#include "BharatHistoryGameState.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FBharatHistoryStateChanged);

/** What every player of a history session sees: the mission, its phase and its objectives. Written by the game mode only. */
UCLASS()
class BHARAT_API ABharatHistoryGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	void SetMissionId(FName InMissionId);
	void SetPhase(EBharatHistoryPhase InPhase);
	void SetObjectives(const TArray<FBharatHistoryObjectiveStatus>& InObjectives);
	void SetCheckpoint(FName InCheckpointId, int32 InCheckpointCount);

	UFUNCTION(BlueprintPure, Category = "Bharat|History") FName GetMissionId() const { return MissionId; }
	UFUNCTION(BlueprintPure, Category = "Bharat|History") EBharatHistoryPhase GetPhase() const { return Phase; }
	UFUNCTION(BlueprintPure, Category = "Bharat|History") TArray<FBharatHistoryObjectiveStatus> GetObjectives() const { return Objectives; }
	UFUNCTION(BlueprintPure, Category = "Bharat|History") FName GetCheckpointId() const { return CheckpointId; }
	UFUNCTION(BlueprintPure, Category = "Bharat|History") int32 GetCheckpointCount() const { return CheckpointCount; }

	/** Any of the values above changed. */
	UPROPERTY(BlueprintAssignable, Category = "Bharat|History")
	FBharatHistoryStateChanged OnHistoryStateChanged;

protected:
	UFUNCTION() void OnRep_Phase();
	UFUNCTION() void OnRep_State();

	/** Streamed levels are not replicated, so the server and each client switch to the present-day site themselves. */
	void ShowSiteToday();

	UPROPERTY(ReplicatedUsing = OnRep_Phase) FName MissionId;
	UPROPERTY(ReplicatedUsing = OnRep_Phase) EBharatHistoryPhase Phase = EBharatHistoryPhase::WaitingForPlayers;
	UPROPERTY(ReplicatedUsing = OnRep_State) TArray<FBharatHistoryObjectiveStatus> Objectives;
	UPROPERTY(ReplicatedUsing = OnRep_State) FName CheckpointId;
	UPROPERTY(ReplicatedUsing = OnRep_State) int32 CheckpointCount = 0;

	bool bShowingToday = false;
};
