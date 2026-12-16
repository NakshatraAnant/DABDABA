// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "History/BharatHistoryTypes.h"

#include "BharatHistoryMissionDefinition.generated.h"

/**
 * One Itihaas flashback mission (docs/05_History_and_heritage.md, PLAN.md M9.2). Built at runtime from the
 * HistoryMissions content table, or authored as an asset of primary type "HistoryMission" (an asset with the same id wins).
 * Every definition is checked against the engine-free history rules before it can be started (ValidateAgainstRules).
 */
UCLASS(BlueprintType)
class BHARAT_API UBharatHistoryMissionDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	static const FPrimaryAssetType PrimaryAssetType;

	virtual FPrimaryAssetId GetPrimaryAssetId() const override;

	/** Fills this definition from a table row. Returns false (with reasons) if a JSON column or enum does not parse. */
	bool InitFromRow(const FBharatHistoryMissionRow& Row, TArray<FString>& OutProblems);

	/**
	 * Every rule of docs/05 and CLAUDE.md "Sensitive history rules": places exist and are not High, playability permits
	 * the mission type, armies with named commanders, no damage outside fighting missions or against civilians and
	 * places of worship, sacred figures never playable or fighting, rewards only badges/knowledge/cosmetics, outcome
	 * locked, ending at the real site. Empty result means the mission may run.
	 */
	TArray<FString> ValidateAgainstRules(const TArray<const FBharatHistoryPlaceRow*>& Places) const;

	UFUNCTION(BlueprintPure, Category = "Bharat|History")
	bool AllowsPlayerViolence() const;

	UFUNCTION(BlueprintPure, Category = "Bharat|History")
	bool HasDamageDealingObjective() const;

	const FBharatHistoryObjective* FindObjective(FName ObjectiveId) const;
	const FBharatHistoryCheckpoint* FindCheckpointAfter(FName ObjectiveId) const;
	const FBharatHistoryCheckpoint* FindCheckpoint(FName CheckpointId) const;
	const FBharatHistoryLoadout* FindLoadout(FName SideId) const;
	const FBharatHistoryFailState* FindFailStateByTrigger(FName Trigger) const;

	UFUNCTION(BlueprintPure, Category = "Bharat|History")
	TArray<FBharatHistoryDialogueLine> GetDialogueForObjective(FName ObjectiveId) const;

	UFUNCTION(BlueprintPure, Category = "Bharat|History")
	FName GetFirstPlayableSide() const;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mission") FName MissionId;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mission") FText DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mission") FText Summary;
	/** Dataset rows (H###) this mission is set at. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mission") TArray<FName> PlaceIds;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mission") FString Era;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mission") int32 Year = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mission") FText DateLabel;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mission") EBharatHistoryMissionType MissionType = EBharatHistoryMissionType::Battle;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mission") bool bFlagship = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mission") bool bFullyAuthored = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mission", meta = (ClampMin = "1", ClampMax = "8")) int32 MaxPlayers = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mission") int32 DurationMinutesMin = 20;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mission") int32 DurationMinutesMax = 45;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mission") TSoftObjectPtr<UWorld> Level;
	/** Present-day sub-level streamed in for the ending at the real site today. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mission") TSoftObjectPtr<UWorld> EndingLevel;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sides") TArray<FBharatHistorySide> Sides;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sides") TArray<FBharatHistoryCharacter> Characters;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Objectives") TArray<FBharatHistoryObjective> Objectives;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Objectives") TArray<FBharatHistoryCheckpoint> Checkpoints;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Objectives") TArray<FBharatHistoryFailState> FailStates;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Realism") TArray<FBharatHistoryLoadout> Loadouts;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Realism") FText WeatherSeason;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Realism") FText WeatherCondition;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Realism") int32 WeatherMonth = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Realism") TArray<FString> SpokenLanguages;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Realism") TArray<FString> SubtitleLanguages;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Realism") TArray<FBharatHistoryDialogueLine> Dialogue;

	/** The battle ends the way it really ended. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "What really happened") FString HistoricalOutcome;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "What really happened") bool bOutcomeLocked = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "What really happened") FText WhatReallyHappened;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "What really happened") TArray<FBharatHistorySource> Sources;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "What really happened") TArray<FBharatHistoryDisagreement> Disagreements;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "What really happened") FBharatHistoryEnding Ending;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "What really happened") TArray<FString> ProtectedSites;

	/** Badges, guide knowledge and period cosmetics only. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rewards") TArray<FBharatHistoryReward> Rewards;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rewards") TArray<FBharatHistoryQuizQuestion> Quiz;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rewards", meta = (ClampMin = "1", ClampMax = "100")) int32 QuizPassPercent = 75;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Review") bool bLegalReview = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Review") bool bCommunityReview = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Review") bool bLocationCheck = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Review") FText SensitivityNotes;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mechanics") FBharatHistoryMechanics Mechanics;
};
