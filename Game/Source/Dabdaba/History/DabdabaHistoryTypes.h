// Copyright DABDABA. All rights reserved.
//
// Types of the history-mission system (docs/05_History_and_heritage.md; docs/dev/CONTRACTS.md sections 2, 4 and 9).
// Row structs read the generated HistoryMissions.json and HistoryPlaces.json; the mission structs are the parsed,
// designer-facing form used by UDabdabaHistoryMissionDefinition.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"

#include "DabdabaHistoryTypes.generated.h"

class FJsonObject;

DABDABA_API DECLARE_LOG_CATEGORY_EXTERN(LogDabdabaHistory, Log, All);

/** Actor tags the history rules read. Level scripts and designers put them on actors; the game mode enforces them. */
namespace DabdabaHistoryTags
{
	inline const FName Civilian(TEXT("Dabdaba.History.Civilian"));
	inline const FName PlaceOfWorship(TEXT("Dabdaba.History.PlaceOfWorship"));
	inline const FName SacredFigure(TEXT("Dabdaba.History.SacredFigure"));
	inline const FName Enemy(TEXT("Dabdaba.History.Enemy"));
	inline const FName EnemyVessel(TEXT("Dabdaba.History.EnemyVessel"));
	inline const FName MilitaryStructure(TEXT("Dabdaba.History.MilitaryStructure"));
	inline const FName Ally(TEXT("Dabdaba.History.Ally"));
	/** Period-only actors hidden when the ending switches to the site as it is today. */
	inline const FName Period(TEXT("Dabdaba.History.Period"));
	/** Present-day actors hidden during the period part of the mission. */
	inline const FName Today(TEXT("Dabdaba.History.Today"));
	/** Escorted NPCs carry this tag; the objective id goes in a second tag. */
	inline const FName Escort(TEXT("Dabdaba.History.Escort"));
}

UENUM(BlueprintType)
enum class EDabdabaHistoryMissionType : uint8
{
	Battle,
	Siege,
	Naval,
	Uprising,
	NonViolent,
	Witness,
	Exploration,
	Story
};

UENUM(BlueprintType)
enum class EDabdabaHistorySideKind : uint8
{
	Army,
	Navy,
	StateForce,
	Movement,
	Civilians
};

UENUM(BlueprintType)
enum class EDabdabaHistoryCharacterKind : uint8
{
	Historical,
	Fictional,
	SacredFigure,
	SikhGuru
};

UENUM(BlueprintType)
enum class EDabdabaHistoryDepiction : uint8
{
	Shown,
	VoiceOnly,
	NarrationOnly
};

UENUM(BlueprintType)
enum class EDabdabaHistoryObjectiveKind : uint8
{
	Reach,
	Escort,
	Defend,
	Broadcast,
	StealthAvoid,
	Gather,
	Speak,
	Witness,
	Interact,
	Defeat,
	Capture
};

UENUM(BlueprintType)
enum class EDabdabaHistoryTargetKind : uint8
{
	None,
	Location,
	Item,
	Ally,
	EnemyArmy,
	EnemyVessel,
	MilitaryStructure,
	Civilian,
	PlaceOfWorship,
	SacredFigure
};

UENUM(BlueprintType)
enum class EDabdabaHistoryRewardKind : uint8
{
	Badge,
	GuideKnowledge,
	PeriodCosmetic,
	/** Anything else (Cash, Gold, items, weapons): refused by the rules and never granted. */
	Forbidden
};

UENUM(BlueprintType)
enum class EDabdabaHistoryObjectiveState : uint8
{
	Locked,
	Active,
	Complete
};

/** Where a running session is. Replicated by ADabdabaHistoryGameState. */
UENUM(BlueprintType)
enum class EDabdabaHistoryPhase : uint8
{
	WaitingForPlayers,
	InProgress,
	Ending,
	Debrief,
	Returning
};

USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaHistoryCommander
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FString Name;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FString Role;
	/** False when the sources record no name and Name describes the role instead. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") bool bAttested = true;
};

USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaHistorySide
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FName Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FText Name;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") EDabdabaHistorySideKind Kind = EDabdabaHistorySideKind::Army;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") bool bPlayable = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") TArray<FDabdabaHistoryCommander> Commanders;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FText Motive;
};

USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaHistoryCharacter
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FName Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FText Name;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") EDabdabaHistoryCharacterKind Kind = EDabdabaHistoryCharacterKind::Fictional;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") EDabdabaHistoryDepiction Depiction = EDabdabaHistoryDepiction::Shown;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") bool bPlayable = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") bool bCombatant = false;
};

USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaHistoryObjective
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FName Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") EDabdabaHistoryObjectiveKind Kind = EDabdabaHistoryObjectiveKind::Reach;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FText Title;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FText TitleHindi;
	/** Mission point id, item id or scene id in the level. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FName Target;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") EDabdabaHistoryTargetKind TargetKind = EDabdabaHistoryTargetKind::Location;
	/** Items to gather, interactions, broadcast segments, enemies to defeat... */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") int32 Count = 1;
	/** Witness and defend objectives last this long. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") float DurationSeconds = 0.f;
	/** Broadcast objectives: the slot opens this many seconds after the objective activates (0 = no schedule). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") float ScheduleSlotSeconds = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") TArray<FName> Requires;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") bool bFinal = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") bool bOptional = false;
};

USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaHistoryCheckpoint
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FName Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FName AfterObjective;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FText Title;
	/** Mission point where players respawn after a restart. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FName SpawnPoint;
};

USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaHistoryFailState
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FName Id;
	/** searched_with_contraband, direction_fix_before_history, broadcast_slot_missed, escort_searched_with_contraband, defend_point_lost, ... */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FName Trigger;
	/** restart_checkpoint or fail_optional. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FName Consequence;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FName Line;
};

USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaHistoryLoadout
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FName SideId;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") TArray<FName> Clothing;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") TArray<FName> Weapons;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") TArray<FName> Items;
};

USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaHistorySource
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FString Author;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FString Title;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") int32 Year = 0;
	/** primary or history. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FString Kind;
};

USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaHistoryDisagreement
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FText Topic;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FText Note;
};

USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaHistoryEnding
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FName PlaceId;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FText SiteToday;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") double Lat = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") double Lon = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FText Description;
};

USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaHistoryReward
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") EDabdabaHistoryRewardKind Kind = EDabdabaHistoryRewardKind::Badge;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FName Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FText Name;
};

USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaHistoryQuizQuestion
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FText Question;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") TArray<FText> Options;
	/** Graded on the session server only; clients never send a score. */
	UPROPERTY(EditAnywhere, Category = "History") int32 Answer = 0;
};

USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaHistoryDialogueLine
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FName Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FName Objective;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FName Speaker;
	/** Language spoken in the scene; the subtitles carry English and Hindi. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FString Language;
	/** The person's recorded words (true) or a short dramatised line (false). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") bool bAttested = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FText English;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FText Hindi;
};

/** Tunable numbers of the mission's mechanics (history_missions.json "mechanics"). Defaults equal the Quit India row. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaHistoryMechanics
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radio") float TargetWavelengthM = 42.34f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radio") float ToleranceM = 0.1f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radio") float DriftMPerSecond = 0.015f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radio") float MaxDialRateMPerSecond = 0.05f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radio") float MinSignalQuality = 0.6f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radio") float SegmentSeconds = 20.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radio") int32 PartsRequired = 4;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Radio") float ScheduleToleranceSeconds = 45.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DirectionFinding") float BaseErrorDeg = 12.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DirectionFinding") float MinErrorDeg = 1.5f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DirectionFinding") float LockSeconds = 40.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DirectionFinding") float ErrorGrowthDistanceM = 1500.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DirectionFinding") float FixRadiusM = 60.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DirectionFinding") float BearingIntervalSeconds = 6.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DirectionFinding") int32 VanCount = 3;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DirectionFinding") float VanSpeedMps = 7.f;
	/** Objectives during which the detection vans hunt the station. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DirectionFinding") TArray<FName> VansActiveDuring;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stealth") float ViewRangeM = 18.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stealth") float ViewHalfAngleDeg = 55.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stealth") float BaseGainPerSecond = 0.12f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stealth") float ContrabandGainPerItem = 0.08f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stealth") float RunningMultiplier = 2.5f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stealth") float CrowdCoverPerPerson = 0.07f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stealth") float MaxCrowdCover = 0.6f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stealth") float DecayPerSecond = 0.08f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stealth") float QuestionThreshold = 0.5f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stealth") float SearchThreshold = 1.f;
	/** Above this speed a player counts as running. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stealth") float RunningSpeedMps = 3.5f;
	/** Civilians within this radius give crowd cover. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stealth") float CrowdRadiusM = 5.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stealth") int32 EscortContraband = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stealth") float EscortConcealment = 0.5f;
	/** Server-side reach check for every interaction. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stealth") float InteractRangeM = 2.5f;
	/** Concealment 0..1 of each container the player can carry hidden items in. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stealth") TMap<FName, float> ConcealmentItems;
	/** How many contraband units each carried item counts as. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stealth") TMap<FName, int32> ContrabandItems;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Scoring") int32 BasePoints = 60;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Scoring") int32 PointsPerOptional = 10;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Scoring") int32 PenaltyPerRestart = 5;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Scoring") int32 PenaltyPerDetection = 3;
};

/** One row of the generated HistoryPlaces.json (data/india_history_places.json). */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaHistoryPlaceRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FString Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FString DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FString Type;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FString Era;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FString When;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") int32 Year = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FString State;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") double Lat = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") double Lon = 0.0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FString LocationAccuracy;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FString Summary;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FString GameUse;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FString Playability;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "History") FString Sensitivity;
};

/** One row of the generated HistoryMissions.json (data/tables/history_missions.json "missions"). */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaHistoryMissionRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "History") FString Id;
	UPROPERTY(EditAnywhere, Category = "History") FString DisplayName;
	UPROPERTY(EditAnywhere, Category = "History") FString Status;
	UPROPERTY(EditAnywhere, Category = "History") bool bFlagship = false;
	UPROPERTY(EditAnywhere, Category = "History") int32 FlagshipNumber = 0;
	UPROPERTY(EditAnywhere, Category = "History") TArray<FString> PlaceIds;
	UPROPERTY(EditAnywhere, Category = "History") FString Era;
	UPROPERTY(EditAnywhere, Category = "History") int32 Year = 0;
	UPROPERTY(EditAnywhere, Category = "History") FString DateLabel;
	UPROPERTY(EditAnywhere, Category = "History") FString MissionType;
	UPROPERTY(EditAnywhere, Category = "History") int32 MaxPlayers = 1;
	UPROPERTY(EditAnywhere, Category = "History") int32 DurationMinutesMin = 20;
	UPROPERTY(EditAnywhere, Category = "History") int32 DurationMinutesMax = 45;
	UPROPERTY(EditAnywhere, Category = "History") FString Level;
	UPROPERTY(EditAnywhere, Category = "History") FString EndingLevel;
	UPROPERTY(EditAnywhere, Category = "History") FString Summary;
	UPROPERTY(EditAnywhere, Category = "History") FString SidesJson;
	UPROPERTY(EditAnywhere, Category = "History") FString CharactersJson;
	UPROPERTY(EditAnywhere, Category = "History") FString ObjectivesJson;
	UPROPERTY(EditAnywhere, Category = "History") FString CheckpointsJson;
	UPROPERTY(EditAnywhere, Category = "History") FString FailStatesJson;
	UPROPERTY(EditAnywhere, Category = "History") FString LoadoutsJson;
	UPROPERTY(EditAnywhere, Category = "History") FString WeatherSeason;
	UPROPERTY(EditAnywhere, Category = "History") FString WeatherCondition;
	UPROPERTY(EditAnywhere, Category = "History") int32 WeatherMonth = 1;
	UPROPERTY(EditAnywhere, Category = "History") TArray<FString> LanguagesSpoken;
	UPROPERTY(EditAnywhere, Category = "History") TArray<FString> LanguagesSubtitles;
	UPROPERTY(EditAnywhere, Category = "History") FString HistoricalOutcome;
	UPROPERTY(EditAnywhere, Category = "History") bool bOutcomeLocked = false;
	UPROPERTY(EditAnywhere, Category = "History") FString WhatReallyHappened;
	UPROPERTY(EditAnywhere, Category = "History") FString SourcesJson;
	UPROPERTY(EditAnywhere, Category = "History") FString DisagreementsJson;
	UPROPERTY(EditAnywhere, Category = "History") FString EndingPlaceId;
	UPROPERTY(EditAnywhere, Category = "History") FString EndingSiteToday;
	UPROPERTY(EditAnywhere, Category = "History") double EndingLat = 0.0;
	UPROPERTY(EditAnywhere, Category = "History") double EndingLon = 0.0;
	UPROPERTY(EditAnywhere, Category = "History") FString EndingDescription;
	UPROPERTY(EditAnywhere, Category = "History") TArray<FString> ProtectedSites;
	UPROPERTY(EditAnywhere, Category = "History") FString RewardsJson;
	UPROPERTY(EditAnywhere, Category = "History") int32 QuizPassPercent = 75;
	UPROPERTY(EditAnywhere, Category = "History") FString QuizQuestionsJson;
	UPROPERTY(EditAnywhere, Category = "History") bool bReviewLegalBns196299 = false;
	UPROPERTY(EditAnywhere, Category = "History") bool bReviewCommunityReaders = false;
	UPROPERTY(EditAnywhere, Category = "History") int32 ReviewHistorianReviewsRequired = 2;
	UPROPERTY(EditAnywhere, Category = "History") bool bReviewLocationCheck = false;
	UPROPERTY(EditAnywhere, Category = "History") FString SensitivityNotes;
	UPROPERTY(EditAnywhere, Category = "History") FString DialogueJson;
	/** Objectives that happen at the site as it is today, before and after the past. */
	UPROPERTY(EditAnywhere, Category = "History") TArray<FString> PresentObjectives;
	/** Objectives during which nobody carries or uses a weapon, such as the aftermath of a battle. */
	UPROPERTY(EditAnywhere, Category = "History") TArray<FString> UnarmedObjectives;
	/** The ancestor whose eyes the past is seen through (campaign.json), or empty. */
	UPROPERTY(EditAnywhere, Category = "History") FString Ancestor;

	UPROPERTY(EditAnywhere, Category = "Mechanics") float MechanicsRadioTargetWavelengthM = 42.34f;
	UPROPERTY(EditAnywhere, Category = "Mechanics") float MechanicsRadioToleranceM = 0.1f;
	UPROPERTY(EditAnywhere, Category = "Mechanics") float MechanicsRadioDriftMPerS = 0.015f;
	UPROPERTY(EditAnywhere, Category = "Mechanics") float MechanicsRadioMaxDialRateMPerS = 0.05f;
	UPROPERTY(EditAnywhere, Category = "Mechanics") float MechanicsRadioMinSignalQuality = 0.6f;
	UPROPERTY(EditAnywhere, Category = "Mechanics") float MechanicsRadioSegmentS = 20.f;
	UPROPERTY(EditAnywhere, Category = "Mechanics") int32 MechanicsRadioPartsRequired = 4;
	UPROPERTY(EditAnywhere, Category = "Mechanics") float MechanicsRadioScheduleToleranceS = 45.f;
	UPROPERTY(EditAnywhere, Category = "Mechanics") float MechanicsDirectionFindingBaseErrorDeg = 12.f;
	UPROPERTY(EditAnywhere, Category = "Mechanics") float MechanicsDirectionFindingMinErrorDeg = 1.5f;
	UPROPERTY(EditAnywhere, Category = "Mechanics") float MechanicsDirectionFindingLockS = 40.f;
	UPROPERTY(EditAnywhere, Category = "Mechanics") float MechanicsDirectionFindingErrorGrowthDistanceM = 1500.f;
	UPROPERTY(EditAnywhere, Category = "Mechanics") float MechanicsDirectionFindingFixRadiusM = 60.f;
	UPROPERTY(EditAnywhere, Category = "Mechanics") float MechanicsDirectionFindingBearingIntervalS = 6.f;
	UPROPERTY(EditAnywhere, Category = "Mechanics") int32 MechanicsDirectionFindingVanCount = 3;
	UPROPERTY(EditAnywhere, Category = "Mechanics") float MechanicsDirectionFindingVanSpeedMps = 7.f;
	UPROPERTY(EditAnywhere, Category = "Mechanics") float MechanicsStealthViewRangeM = 18.f;
	UPROPERTY(EditAnywhere, Category = "Mechanics") float MechanicsStealthViewHalfAngleDeg = 55.f;
	UPROPERTY(EditAnywhere, Category = "Mechanics") float MechanicsStealthBaseGainPerS = 0.12f;
	UPROPERTY(EditAnywhere, Category = "Mechanics") float MechanicsStealthContrabandGainPerItem = 0.08f;
	UPROPERTY(EditAnywhere, Category = "Mechanics") float MechanicsStealthRunningMultiplier = 2.5f;
	UPROPERTY(EditAnywhere, Category = "Mechanics") float MechanicsStealthCrowdCoverPerPerson = 0.07f;
	UPROPERTY(EditAnywhere, Category = "Mechanics") float MechanicsStealthMaxCrowdCover = 0.6f;
	UPROPERTY(EditAnywhere, Category = "Mechanics") float MechanicsStealthDecayPerS = 0.08f;
	UPROPERTY(EditAnywhere, Category = "Mechanics") float MechanicsStealthQuestionThreshold = 0.5f;
	UPROPERTY(EditAnywhere, Category = "Mechanics") float MechanicsStealthSearchThreshold = 1.f;
	UPROPERTY(EditAnywhere, Category = "Mechanics") TArray<FString> MechanicsDirectionFindingActiveDuring;
	UPROPERTY(EditAnywhere, Category = "Mechanics") float MechanicsStealthRunningSpeedMps = 3.5f;
	UPROPERTY(EditAnywhere, Category = "Mechanics") float MechanicsStealthCrowdRadiusM = 5.f;
	UPROPERTY(EditAnywhere, Category = "Mechanics") int32 MechanicsStealthEscortContraband = 1;
	UPROPERTY(EditAnywhere, Category = "Mechanics") float MechanicsStealthEscortConcealment = 0.5f;
	UPROPERTY(EditAnywhere, Category = "Mechanics") float MechanicsStealthInteractRangeM = 2.5f;
	UPROPERTY(EditAnywhere, Category = "Mechanics") FString MechanicsConcealmentItemsJson;
	UPROPERTY(EditAnywhere, Category = "Mechanics") FString MechanicsContrabandItemsJson;
	UPROPERTY(EditAnywhere, Category = "Mechanics") int32 ScoringBasePoints = 60;
	UPROPERTY(EditAnywhere, Category = "Mechanics") int32 ScoringPointsPerOptional = 10;
	UPROPERTY(EditAnywhere, Category = "Mechanics") int32 ScoringPenaltyPerRestart = 5;
	UPROPERTY(EditAnywhere, Category = "Mechanics") int32 ScoringPenaltyPerDetection = 3;
};

/** The spot in the live city a player returns to (CONTRACTS: history_start_session "return"). */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaHistoryReturnSpot
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "History") FString ServerId;
	UPROPERTY(BlueprintReadWrite, Category = "History") double X = 0.0;
	UPROPERTY(BlueprintReadWrite, Category = "History") double Y = 0.0;
	UPROPERTY(BlueprintReadWrite, Category = "History") double Z = 0.0;
	UPROPERTY(BlueprintReadWrite, Category = "History") double Yaw = 0.0;

	static FDabdabaHistoryReturnSpot FromTransform(const FString& InServerId, const FTransform& Transform);
	FTransform ToTransform() const;
	TSharedRef<FJsonObject> ToJson() const;
	static bool FromJson(const TSharedPtr<FJsonObject>& Json, FDabdabaHistoryReturnSpot& Out);
};

/** What srv_history_session_ticket returns for a joining player (CONTRACTS section 9). */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaHistoryTicketInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "History") FString UserId;
	UPROPERTY(BlueprintReadOnly, Category = "History") FName MissionId;
	UPROPERTY(BlueprintReadOnly, Category = "History") FString SessionId;
	UPROPERTY(BlueprintReadOnly, Category = "History") FDabdabaHistoryReturnSpot Return;
	/** The player's story hero, whose face the ancestor inherits. Both stay empty before a character exists. */
	UPROPERTY(BlueprintReadOnly, Category = "History") FString HeroName;
	TSharedPtr<FJsonObject> HeroLook;

	/** Parses the RPC payload; false if any required field is missing or malformed. */
	static bool FromJson(const TSharedPtr<FJsonObject>& Json, FDabdabaHistoryTicketInfo& Out);
};

/** What history_start_session and history_session_status return to the client. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaHistorySessionGrant
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "History") FString SessionId;
	UPROPERTY(BlueprintReadOnly, Category = "History") FString Host;
	UPROPERTY(BlueprintReadOnly, Category = "History") int32 Port = 0;
	/** starting (the server is still being deployed; Host is empty), ready or failed. */
	UPROPERTY(BlueprintReadOnly, Category = "History") FString Status;
	/** Never logged or shown. */
	FString Ticket;

	bool IsReady() const { return Status == TEXT("ready") && !Host.IsEmpty() && Port > 0; }
	bool IsStarting() const { return Status == TEXT("starting"); }

	static bool FromJson(const TSharedPtr<FJsonObject>& Json, FDabdabaHistorySessionGrant& Out);
};

/** Replicated state of one objective for the HUD. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaHistoryObjectiveStatus
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "History") FName Id;
	UPROPERTY(BlueprintReadOnly, Category = "History") EDabdabaHistoryObjectiveState State = EDabdabaHistoryObjectiveState::Locked;
	UPROPERTY(BlueprintReadOnly, Category = "History") int32 Progress = 0;
	UPROPERTY(BlueprintReadOnly, Category = "History") int32 Target = 1;
};

/** The result a player sees on the "What really happened" screen; sent by the session server. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaHistoryCompletion
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "History") FName MissionId;
	UPROPERTY(BlueprintReadOnly, Category = "History") FString Outcome;
	UPROPERTY(BlueprintReadOnly, Category = "History") int32 Score = 0;
	UPROPERTY(BlueprintReadOnly, Category = "History") int32 CheckpointCount = 0;
	UPROPERTY(BlueprintReadOnly, Category = "History") bool bQuizPassed = false;
	UPROPERTY(BlueprintReadOnly, Category = "History") TArray<FDabdabaHistoryReward> Rewards;
};

/** Parsing helpers for the table's string enums. Unknown strings return false so content mistakes are logged. */
namespace DabdabaHistoryParse
{
	DABDABA_API bool MissionType(const FString& Text, EDabdabaHistoryMissionType& Out);
	DABDABA_API bool SideKind(const FString& Text, EDabdabaHistorySideKind& Out);
	DABDABA_API bool CharacterKind(const FString& Text, EDabdabaHistoryCharacterKind& Out);
	DABDABA_API bool Depiction(const FString& Text, EDabdabaHistoryDepiction& Out);
	DABDABA_API bool ObjectiveKind(const FString& Text, EDabdabaHistoryObjectiveKind& Out);
	DABDABA_API bool TargetKind(const FString& Text, EDabdabaHistoryTargetKind& Out);
	DABDABA_API EDabdabaHistoryRewardKind RewardKind(const FString& Text);
	DABDABA_API FString RewardKindToString(EDabdabaHistoryRewardKind Kind);
}
