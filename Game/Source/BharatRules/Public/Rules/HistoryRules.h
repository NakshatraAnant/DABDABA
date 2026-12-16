// Copyright [Working title]. All rights reserved.
//
// History mission rules (docs/05_History_and_heritage.md, "The rule for sensitive history"; CLAUDE.md "Sensitive history
// rules" and "Hard stops"). Engine-free: the same functions are called by History/ in the game module and tested natively
// over all 128 dataset rows (Tests/HistoryDatasetData.h is generated from data/india_history_places.json).

#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace bharat::rules::history
{
	enum class EPlayability : int
	{
		PlayableMission,
		WitnessMission,
		LoreOnly,
		VisitAndLore,
		ExplorationMission
	};

	enum class ESensitivity : int
	{
		Low,
		Medium,
		High
	};

	enum class EEra : int
	{
		Ancient,
		Medieval,
		Colonial
	};

	/** What a mission is. Decides whether the player may use violence at all. */
	enum class EMissionType : int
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

	/** Who a side is. Enemies are armies (or the state forces of the time), never a religion or community. */
	enum class ESideKind : int
	{
		Army,
		Navy,
		StateForce,
		Movement,
		Civilians
	};

	enum class ECharacterKind : int
	{
		Historical,
		Fictional,
		SacredFigure,
		SikhGuru
	};

	/** How a character appears. Sikh Gurus may only be present through narration (never shown, never voiced). */
	enum class EDepiction : int
	{
		Shown,
		VoiceOnly,
		NarrationOnly
	};

	enum class EObjectiveKind : int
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

	/** What an objective (or a damage event) is aimed at. */
	enum class ETargetKind : int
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

	/** Role of an actor in a running mission, used by the damage policy. */
	enum class EActorRole : int
	{
		Player,
		Ally,
		EnemyCombatant,
		EnemyVessel,
		MilitaryStructure,
		Civilian,
		PlaceOfWorship,
		SacredFigure,
		Neutral
	};

	enum class ERewardKind : int
	{
		Badge,
		GuideKnowledge,
		PeriodCosmetic,
		Forbidden
	};

	// ---------------------------------------------------------------------------------------------------------------
	// Parsing the dataset and table strings. Each returns false for an unknown value so content mistakes are caught.

	bool ParsePlayability(std::string_view Text, EPlayability& Out);
	bool ParseSensitivity(std::string_view Text, ESensitivity& Out);
	bool ParseEra(std::string_view Text, EEra& Out);
	bool ParseMissionType(std::string_view Text, EMissionType& Out);
	bool ParseSideKind(std::string_view Text, ESideKind& Out);
	bool ParseCharacterKind(std::string_view Text, ECharacterKind& Out);
	bool ParseDepiction(std::string_view Text, EDepiction& Out);
	bool ParseObjectiveKind(std::string_view Text, EObjectiveKind& Out);
	bool ParseTargetKind(std::string_view Text, ETargetKind& Out);
	/** Unknown or money/weapon/item kinds map to Forbidden. */
	ERewardKind ParseRewardKind(std::string_view Text);

	// ---------------------------------------------------------------------------------------------------------------
	// What each dataset row allows.

	/** One row of data/india_history_places.json, with only the fields the rules read. */
	struct FHistoryPlace
	{
		std::string Id;
		std::string Name;
		std::string Type;
		EEra Era = EEra::Ancient;
		int Year = 0;
		double Lat = 0.0;
		double Lon = 0.0;
		bool bLocationExact = true;
		EPlayability Playability = EPlayability::VisitAndLore;
		ESensitivity Sensitivity = ESensitivity::Low;
	};

	struct FPlaceAllowance
	{
		/** A plaque, a memorial, the phone history guide and museum lore. Every row has these. */
		bool bLoreAndPlaque = true;
		/** A flashback mission may be built for this row. */
		bool bMissionAllowed = false;
		/** The player may use violence (against armies only). */
		bool bPlayerViolence = false;
		/** The player may choose either side of a war between kingdoms. */
		bool bEitherSide = false;
		/** The player is among those who endured the event, with weapons disabled. */
		bool bWitnessOnly = false;
		/** Legal review against BNS 196 and 299 plus community readers before release (Medium and High). */
		bool bNeedsLegalAndCommunityReview = false;
		/** Coordinates are approximate and must be checked on site or against ASI records before a level is built. */
		bool bNeedsLocationCheck = false;
		/** High sensitivity with a mission-type playability: building it is a hard stop that needs the founder. */
		bool bHardStop = false;
	};

	/** The playability and sensitivity rules for one dataset row. */
	FPlaceAllowance AllowanceFor(const FHistoryPlace& Place);

	/** Mission types a row's playability permits. Lore only and Visit + lore permit none. */
	bool MissionTypeAllowedForPlayability(EMissionType Type, EPlayability Playability);

	/** True for mission types in which the player may use violence (always against armies only). */
	bool MissionTypeAllowsPlayerViolence(EMissionType Type);

	// ---------------------------------------------------------------------------------------------------------------
	// Runtime damage policy (enforced by ABharatHistoryGameMode and UBharatHistorySubsystem::IsDamageAllowed).

	/** Civilians, places of worship and sacred figures are never damaged by anyone, in any era or mission. */
	bool IsAlwaysProtected(EActorRole Role);

	/**
	 * Whether Instigator may damage Target in a mission of this type. Players and allies may only damage enemy combatants,
	 * vessels and military structures, and only in mission types that allow violence; nobody damages protected roles;
	 * sacred figures never fight; there is no friendly fire between players or allies.
	 */
	bool CanDamage(EMissionType Type, EActorRole Instigator, EActorRole Target);

	/** Objective kinds that require the player to deal damage. */
	bool IsDamageDealingObjective(EObjectiveKind Kind);

	/** Targets a damage-dealing objective may name: armies, their vessels and military structures only. */
	bool IsLegitimateMilitaryTarget(ETargetKind Target);

	/** Rewards are badges, guide knowledge and period cosmetics only: never Cash, Gold, items or weapons. */
	bool IsAllowedReward(ERewardKind Kind, std::string_view RewardId);

	/** True if a side label names a religion, faith or community instead of an army or force. */
	bool LabelNamesReligionOrCommunity(std::string_view Label);

	// ---------------------------------------------------------------------------------------------------------------
	// Mission definition validation (the same checks run in native tests over history_missions.json and in Unreal over
	// every UBharatHistoryMissionDefinition).

	struct FMissionCommander
	{
		std::string Name;
		/** False when the sources do not record a name (e.g. Kalinga's leaders); the label then describes the role. */
		bool bAttested = true;
	};

	struct FMissionSide
	{
		std::string Id;
		std::string Name;
		ESideKind Kind = ESideKind::Army;
		bool bPlayable = false;
		std::vector<FMissionCommander> Commanders;
		std::string Motive;
	};

	struct FMissionCharacter
	{
		std::string Id;
		std::string Name;
		ECharacterKind Kind = ECharacterKind::Historical;
		EDepiction Depiction = EDepiction::Shown;
		bool bPlayable = false;
		bool bCombatant = false;
	};

	struct FMissionObjective
	{
		std::string Id;
		EObjectiveKind Kind = EObjectiveKind::Reach;
		ETargetKind TargetKind = ETargetKind::Location;
		std::vector<std::string> Requires;
		bool bFinal = false;
		bool bOptional = false;
	};

	struct FMissionLoadout
	{
		std::string SideId;
		std::vector<std::string> Weapons;
	};

	struct FMissionReward
	{
		std::string Kind;
		std::string Id;
	};

	struct FMissionSpec
	{
		std::string Id;
		std::vector<std::string> PlaceIds;
		EMissionType Type = EMissionType::Battle;
		EEra Era = EEra::Ancient;
		int Year = 0;
		bool bFlagship = false;
		int MaxPlayers = 1;
		int DurationMinutesMin = 20;
		int DurationMinutesMax = 45;
		std::vector<FMissionSide> Sides;
		std::vector<FMissionCharacter> Characters;
		std::vector<FMissionObjective> Objectives;
		/** Objective ids after which a checkpoint is saved. */
		std::vector<std::string> CheckpointAfter;
		std::vector<FMissionLoadout> Loadouts;
		std::vector<FMissionReward> Rewards;
		std::vector<std::string> SpokenLanguages;
		std::vector<std::string> SubtitleLanguages;
		std::string WeatherSeason;
		std::string HistoricalOutcome;
		bool bOutcomeLocked = false;
		int SourceCount = 0;
		int DisagreementCount = 0;
		std::string EndingPlaceId;
		std::string EndingSiteToday;
		double EndingLat = 0.0;
		double EndingLon = 0.0;
		bool bLegalReview = false;
		bool bCommunityReview = false;
		bool bLocationCheck = false;
	};

	struct FRuleProblem
	{
		/** Stable machine code, e.g. "high_sensitivity_place". Tests and tools match on it. */
		std::string Code;
		std::string Message;
	};

	/** Largest co-op party (docs/05: solo or co-op up to 8). */
	inline constexpr int MaxPartySize = 8;

	/** A flagship's ending must be at the real site: within this distance of one of its dataset places. */
	inline constexpr double MaxEndingDistanceKm = 15.0;

	/** Great-circle distance in kilometres. */
	double DistanceKm(double LatA, double LonA, double LatB, double LonB);

	/** Every rule a mission definition must satisfy. Empty result means valid. */
	std::vector<FRuleProblem> ValidateMission(const FMissionSpec& Mission, const std::vector<FHistoryPlace>& Places);

	/** True if Problems contains Code. */
	bool HasProblem(const std::vector<FRuleProblem>& Problems, std::string_view Code);

	// ---------------------------------------------------------------------------------------------------------------
	// Outcome and scoring.

	struct FScoringConfig
	{
		int BasePoints = 60;
		int PointsPerOptionalObjective = 10;
		int PenaltyPerCheckpointRestart = 5;
		int PenaltyPerDetection = 3;
		int MaxScore = 100;
	};

	struct FMissionResult
	{
		/** Always the recorded historical outcome: players do better or worse in their part, the event ends as it ended. */
		std::string Outcome;
		int Score = 0;
	};

	FMissionResult ResolveMission(const std::string& HistoricalOutcome, int OptionalObjectivesDone, int CheckpointRestarts,
		int Detections, const FScoringConfig& Config = {});

	/** Guide licence quiz: passes with at least PassPercent correct. */
	bool QuizPassed(int Correct, int Total, int PassPercent);
}
