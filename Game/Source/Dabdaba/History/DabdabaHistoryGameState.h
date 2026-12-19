// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "History/DabdabaHistoryTypes.h"

#include "DabdabaHistoryGameState.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FDabdabaHistoryStateChanged);

/** What every player of a history session sees: the mission, its phase and its objectives. Written by the game mode only. */
UCLASS()
class DABDABA_API ADabdabaHistoryGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	void SetMissionId(FName InMissionId);
	void SetPhase(EDabdabaHistoryPhase InPhase);
	void SetObjectives(const TArray<FDabdabaHistoryObjectiveStatus>& InObjectives);
	void SetCheckpoint(FName InCheckpointId, int32 InCheckpointCount);

	UFUNCTION(BlueprintPure, Category = "Dabdaba|History") FName GetMissionId() const { return MissionId; }
	UFUNCTION(BlueprintPure, Category = "Dabdaba|History") EDabdabaHistoryPhase GetPhase() const { return Phase; }
	UFUNCTION(BlueprintPure, Category = "Dabdaba|History") TArray<FDabdabaHistoryObjectiveStatus> GetObjectives() const { return Objectives; }
	UFUNCTION(BlueprintPure, Category = "Dabdaba|History") FName GetCheckpointId() const { return CheckpointId; }
	UFUNCTION(BlueprintPure, Category = "Dabdaba|History") int32 GetCheckpointCount() const { return CheckpointCount; }

	/** The running objective is at the real site today: before the past begins, and after it ends. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|History") bool IsPresentDay() const;
	/** Nobody may be armed or hurt during the running objective. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|History") bool IsUnarmed() const;

	/** Any of the values above changed. */
	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|History")
	FDabdabaHistoryStateChanged OnHistoryStateChanged;

protected:
	UFUNCTION() void OnRep_Phase();
	UFUNCTION() void OnRep_State();

	/** Streamed levels are not replicated, so the server and each client switch between the past and today themselves. */
	void ShowRightTime();
	void ShowSite(bool bToday);
	/** Light, air and weather of the chapter or of its site today. Runs on the server too, because rain changes grip. */
	void ShowLook(bool bToday);
	const class UDabdabaHistoryMissionDefinition* GetMission() const;
	bool IsAnyActive(const TArray<FName>& Ids) const;

	UPROPERTY(ReplicatedUsing = OnRep_Phase) FName MissionId;
	UPROPERTY(ReplicatedUsing = OnRep_Phase) EDabdabaHistoryPhase Phase = EDabdabaHistoryPhase::WaitingForPlayers;
	UPROPERTY(ReplicatedUsing = OnRep_State) TArray<FDabdabaHistoryObjectiveStatus> Objectives;
	UPROPERTY(ReplicatedUsing = OnRep_State) FName CheckpointId;
	UPROPERTY(ReplicatedUsing = OnRep_State) int32 CheckpointCount = 0;

	UPROPERTY(Transient) TObjectPtr<class ULevelStreamingDynamic> TodayLevel;

	bool bShowingToday = false;
	/** The chapter's own look was applied. */
	bool bLookShown = false;
};
