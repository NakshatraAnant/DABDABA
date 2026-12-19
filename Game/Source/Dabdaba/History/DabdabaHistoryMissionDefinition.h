// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "History/DabdabaHistoryTypes.h"

#include "DabdabaHistoryMissionDefinition.generated.h"

/**
 * One Itihaas flashback mission (docs/05_History_and_heritage.md, PLAN.md M9.2). Built at runtime from the
 * HistoryMissions content table, or authored as an asset of primary type "HistoryMission" (an asset with the same id wins).
 * Every definition is checked against the engine-free history rules before it can be started (ValidateAgainstRules).
 */
UCLASS(BlueprintType)
class DABDABA_API UDabdabaHistoryMissionDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	static const FPrimaryAssetType PrimaryAssetType;

	virtual FPrimaryAssetId GetPrimaryAssetId() const override;

	/** Fills this definition from a table row. Returns false (with reasons) if a JSON column or enum does not parse. */
	bool InitFromRow(const FDabdabaHistoryMissionRow& Row, TArray<FString>& OutProblems);

	/**
	 * Every rule of docs/05 and CLAUDE.md "Sensitive history rules": places exist and are not High, playability permits
	 * the mission type, armies with named commanders, no damage outside fighting missions or against civilians and
	 * places of worship, sacred figures never playable or fighting, rewards only badges/knowledge/cosmetics, outcome
	 * locked, ending at the real site. Empty result means the mission may run.
	 */
	TArray<FString> ValidateAgainstRules(const TArray<const FDabdabaHistoryPlaceRow*>& Places) const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|History")
	bool AllowsPlayerViolence() const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|History")
	bool HasDamageDealingObjective() const;

	const FDabdabaHistoryObjective* FindObjective(FName ObjectiveId) const;
	const FDabdabaHistoryCheckpoint* FindCheckpointAfter(FName ObjectiveId) const;
	const FDabdabaHistoryCheckpoint* FindCheckpoint(FName CheckpointId) const;
	const FDabdabaHistoryLoadout* FindLoadout(FName SideId) const;
	const FDabdabaHistoryFailState* FindFailStateByTrigger(FName Trigger) const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|History")
	TArray<FDabdabaHistoryDialogueLine> GetDialogueForObjective(FName ObjectiveId) const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|History")
	FName GetFirstPlayableSide() const;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mission") FName MissionId;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mission") FText DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mission") FText Summary;
	/** Dataset rows (H###) this mission is set at. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mission") TArray<FName> PlaceIds;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mission") FString Era;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mission") int32 Year = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mission") FText DateLabel;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mission") EDabdabaHistoryMissionType MissionType = EDabdabaHistoryMissionType::Battle;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mission") bool bFlagship = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mission") bool bFullyAuthored = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mission", meta = (ClampMin = "1", ClampMax = "8")) int32 MaxPlayers = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mission") int32 DurationMinutesMin = 20;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mission") int32 DurationMinutesMax = 45;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mission") TSoftObjectPtr<UWorld> Level;
	/** Present-day sub-level streamed in for the ending at the real site today. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mission") TSoftObjectPtr<UWorld> EndingLevel;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sides") TArray<FDabdabaHistorySide> Sides;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sides") TArray<FDabdabaHistoryCharacter> Characters;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Objectives") TArray<FDabdabaHistoryObjective> Objectives;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Objectives") TArray<FDabdabaHistoryCheckpoint> Checkpoints;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Objectives") TArray<FDabdabaHistoryFailState> FailStates;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Realism") TArray<FDabdabaHistoryLoadout> Loadouts;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Realism") FText WeatherSeason;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Realism") FText WeatherCondition;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Realism") int32 WeatherMonth = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Realism") TArray<FString> SpokenLanguages;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Realism") TArray<FString> SubtitleLanguages;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Realism") TArray<FDabdabaHistoryDialogueLine> Dialogue;

	/** Objectives set at the real site today; the rest happen in the past. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") TArray<FName> PresentObjectives;
	/** Objectives without any weapon or damage. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") TArray<FName> UnarmedObjectives;
	/** Whose eyes the past is seen through, or None. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Story") FName Ancestor;

	/** The battle ends the way it really ended. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "What really happened") FString HistoricalOutcome;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "What really happened") bool bOutcomeLocked = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "What really happened") FText WhatReallyHappened;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "What really happened") TArray<FDabdabaHistorySource> Sources;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "What really happened") TArray<FDabdabaHistoryDisagreement> Disagreements;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "What really happened") FDabdabaHistoryEnding Ending;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "What really happened") TArray<FString> ProtectedSites;

	/** Badges, guide knowledge and period cosmetics only. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rewards") TArray<FDabdabaHistoryReward> Rewards;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rewards") TArray<FDabdabaHistoryQuizQuestion> Quiz;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rewards", meta = (ClampMin = "1", ClampMax = "100")) int32 QuizPassPercent = 75;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Review") bool bLegalReview = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Review") bool bCommunityReview = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Review") bool bLocationCheck = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Review") FText SensitivityNotes;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mechanics") FDabdabaHistoryMechanics Mechanics;
};
