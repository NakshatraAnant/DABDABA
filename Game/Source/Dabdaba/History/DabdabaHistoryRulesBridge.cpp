// Copyright DABDABA. All rights reserved.

#include "History/DabdabaHistoryRulesBridge.h"

#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "History/DabdabaHistoryMissionDefinition.h"

namespace R = dabdaba::rules::history;

namespace
{
	std::string ToStd(const FString& Text)
	{
		return std::string(TCHAR_TO_UTF8(*Text));
	}

	std::string ToStd(const FName& Name)
	{
		return ToStd(Name.ToString());
	}

	std::string ToStd(const FText& Text)
	{
		return ToStd(Text.ToString());
	}
}

namespace DabdabaHistoryBridge
{
	bool ToRulesPlace(const FDabdabaHistoryPlaceRow& Row, R::FHistoryPlace& Out)
	{
		R::FHistoryPlace Place;
		Place.Id = ToStd(Row.Id);
		Place.Name = ToStd(Row.DisplayName);
		Place.Type = ToStd(Row.Type);
		Place.Year = Row.Year;
		Place.Lat = Row.Lat;
		Place.Lon = Row.Lon;
		Place.bLocationExact = Row.LocationAccuracy == TEXT("Exact");
		if (!R::ParseEra(ToStd(Row.Era), Place.Era) || !R::ParsePlayability(ToStd(Row.Playability), Place.Playability)
			|| !R::ParseSensitivity(ToStd(Row.Sensitivity), Place.Sensitivity))
		{
			return false;
		}
		Out = Place;
		return true;
	}

	std::vector<R::FHistoryPlace> ToRulesPlaces(const TArray<const FDabdabaHistoryPlaceRow*>& Rows)
	{
		std::vector<R::FHistoryPlace> Places;
		Places.reserve(static_cast<std::size_t>(Rows.Num()));
		for (const FDabdabaHistoryPlaceRow* Row : Rows)
		{
			R::FHistoryPlace Place;
			if (Row && ToRulesPlace(*Row, Place))
			{
				Places.push_back(Place);
			}
			else if (Row)
			{
				UE_LOG(LogDabdabaHistory, Error, TEXT("History place %s has an unknown era, playability or sensitivity"), *Row->Id);
			}
		}
		return Places;
	}

	R::EMissionType ToRules(EDabdabaHistoryMissionType Type)
	{
		return static_cast<R::EMissionType>(static_cast<int>(Type));
	}

	R::FMissionSpec ToRulesSpec(const UDabdabaHistoryMissionDefinition& Definition)
	{
		R::FMissionSpec Spec;
		Spec.Id = ToStd(Definition.MissionId);
		for (const FName& PlaceId : Definition.PlaceIds)
		{
			Spec.PlaceIds.push_back(ToStd(PlaceId));
		}
		Spec.Type = ToRules(Definition.MissionType);
		if (!R::ParseEra(ToStd(Definition.Era), Spec.Era))
		{
			// An unknown era can never match a place, so validation reports era_mismatch.
			Spec.Era = static_cast<R::EEra>(-1);
		}
		Spec.Year = Definition.Year;
		Spec.bFlagship = Definition.bFlagship;
		Spec.MaxPlayers = Definition.MaxPlayers;
		Spec.DurationMinutesMin = Definition.DurationMinutesMin;
		Spec.DurationMinutesMax = Definition.DurationMinutesMax;
		for (const FDabdabaHistorySide& Side : Definition.Sides)
		{
			R::FMissionSide Out;
			Out.Id = ToStd(Side.Id);
			Out.Name = ToStd(Side.Name);
			Out.Kind = static_cast<R::ESideKind>(static_cast<int>(Side.Kind));
			Out.bPlayable = Side.bPlayable;
			Out.Motive = ToStd(Side.Motive);
			for (const FDabdabaHistoryCommander& Commander : Side.Commanders)
			{
				Out.Commanders.push_back({ToStd(Commander.Name), Commander.bAttested});
			}
			Spec.Sides.push_back(Out);
		}
		for (const FDabdabaHistoryCharacter& Character : Definition.Characters)
		{
			Spec.Characters.push_back({ToStd(Character.Id), ToStd(Character.Name), static_cast<R::ECharacterKind>(static_cast<int>(Character.Kind)),
				static_cast<R::EDepiction>(static_cast<int>(Character.Depiction)), Character.bPlayable, Character.bCombatant});
		}
		for (const FDabdabaHistoryObjective& Objective : Definition.Objectives)
		{
			R::FMissionObjective Out;
			Out.Id = ToStd(Objective.Id);
			Out.Kind = static_cast<R::EObjectiveKind>(static_cast<int>(Objective.Kind));
			Out.TargetKind = static_cast<R::ETargetKind>(static_cast<int>(Objective.TargetKind));
			for (const FName& Required : Objective.Requires)
			{
				Out.Requires.push_back(ToStd(Required));
			}
			Out.bFinal = Objective.bFinal;
			Out.bOptional = Objective.bOptional;
			Spec.Objectives.push_back(Out);
		}
		for (const FDabdabaHistoryCheckpoint& Checkpoint : Definition.Checkpoints)
		{
			Spec.CheckpointAfter.push_back(ToStd(Checkpoint.AfterObjective));
		}
		for (const FDabdabaHistoryLoadout& Loadout : Definition.Loadouts)
		{
			R::FMissionLoadout Out;
			Out.SideId = ToStd(Loadout.SideId);
			for (const FName& Weapon : Loadout.Weapons)
			{
				Out.Weapons.push_back(ToStd(Weapon));
			}
			Spec.Loadouts.push_back(Out);
		}
		for (const FDabdabaHistoryReward& Reward : Definition.Rewards)
		{
			Spec.Rewards.push_back({ToStd(DabdabaHistoryParse::RewardKindToString(Reward.Kind)), ToStd(Reward.Id)});
		}
		for (const FString& Language : Definition.SpokenLanguages)
		{
			Spec.SpokenLanguages.push_back(ToStd(Language));
		}
		for (const FString& Language : Definition.SubtitleLanguages)
		{
			Spec.SubtitleLanguages.push_back(ToStd(Language));
		}
		Spec.WeatherSeason = ToStd(Definition.WeatherSeason);
		Spec.HistoricalOutcome = ToStd(Definition.HistoricalOutcome);
		Spec.bOutcomeLocked = Definition.bOutcomeLocked;
		Spec.SourceCount = Definition.Sources.Num();
		Spec.DisagreementCount = Definition.Disagreements.Num();
		Spec.EndingPlaceId = Definition.Ending.PlaceId.IsNone() ? std::string() : ToStd(Definition.Ending.PlaceId);
		Spec.EndingSiteToday = ToStd(Definition.Ending.SiteToday);
		Spec.EndingLat = Definition.Ending.Lat;
		Spec.EndingLon = Definition.Ending.Lon;
		Spec.bLegalReview = Definition.bLegalReview;
		Spec.bCommunityReview = Definition.bCommunityReview;
		Spec.bLocationCheck = Definition.bLocationCheck;
		return Spec;
	}

	R::FRadioConfig ToRadioConfig(const FDabdabaHistoryMechanics& M)
	{
		R::FRadioConfig C;
		C.TargetWavelengthM = M.TargetWavelengthM;
		C.ToleranceM = M.ToleranceM;
		C.DriftMPerSecond = M.DriftMPerSecond;
		C.MaxDialRateMPerSecond = M.MaxDialRateMPerSecond;
		C.MinSignalQuality = M.MinSignalQuality;
		C.SegmentSeconds = M.SegmentSeconds;
		C.PartsRequired = M.PartsRequired;
		C.ScheduleToleranceSeconds = M.ScheduleToleranceSeconds;
		return C;
	}

	R::FDirectionFindingConfig ToDirectionFindingConfig(const FDabdabaHistoryMechanics& M)
	{
		R::FDirectionFindingConfig C;
		C.BaseErrorDeg = M.BaseErrorDeg;
		C.MinErrorDeg = M.MinErrorDeg;
		C.LockSeconds = M.LockSeconds;
		C.ErrorGrowthDistanceM = M.ErrorGrowthDistanceM;
		C.FixRadiusM = M.FixRadiusM;
		C.BearingIntervalSeconds = M.BearingIntervalSeconds;
		C.VanCount = M.VanCount;
		C.VanSpeedMps = M.VanSpeedMps;
		return C;
	}

	R::FStealthConfig ToStealthConfig(const FDabdabaHistoryMechanics& M)
	{
		R::FStealthConfig C;
		C.ViewRangeM = M.ViewRangeM;
		C.ViewHalfAngleDeg = M.ViewHalfAngleDeg;
		C.BaseGainPerSecond = M.BaseGainPerSecond;
		C.ContrabandGainPerItem = M.ContrabandGainPerItem;
		C.RunningMultiplier = M.RunningMultiplier;
		C.CrowdCoverPerPerson = M.CrowdCoverPerPerson;
		C.MaxCrowdCover = M.MaxCrowdCover;
		C.DecayPerSecond = M.DecayPerSecond;
		C.QuestionThreshold = M.QuestionThreshold;
		C.SearchThreshold = M.SearchThreshold;
		return C;
	}

	R::FScoringConfig ToScoringConfig(const FDabdabaHistoryMechanics& M)
	{
		R::FScoringConfig C;
		C.BasePoints = M.BasePoints;
		C.PointsPerOptionalObjective = M.PointsPerOptional;
		C.PenaltyPerCheckpointRestart = M.PenaltyPerRestart;
		C.PenaltyPerDetection = M.PenaltyPerDetection;
		return C;
	}

	R::EActorRole RoleOf(const AActor* Actor)
	{
		if (!Actor)
		{
			return R::EActorRole::Neutral;
		}
		// Protected tags win over everything else, so a mis-tagged actor errs on the side of safety.
		if (Actor->ActorHasTag(DabdabaHistoryTags::PlaceOfWorship))
		{
			return R::EActorRole::PlaceOfWorship;
		}
		if (Actor->ActorHasTag(DabdabaHistoryTags::SacredFigure))
		{
			return R::EActorRole::SacredFigure;
		}
		if (Actor->ActorHasTag(DabdabaHistoryTags::Civilian))
		{
			return R::EActorRole::Civilian;
		}
		if (const APawn* Pawn = Cast<APawn>(Actor); Pawn && Pawn->IsPlayerControlled())
		{
			return R::EActorRole::Player;
		}
		if (Actor->ActorHasTag(DabdabaHistoryTags::Ally))
		{
			return R::EActorRole::Ally;
		}
		if (Actor->ActorHasTag(DabdabaHistoryTags::EnemyVessel))
		{
			return R::EActorRole::EnemyVessel;
		}
		if (Actor->ActorHasTag(DabdabaHistoryTags::Enemy))
		{
			return R::EActorRole::EnemyCombatant;
		}
		if (Actor->ActorHasTag(DabdabaHistoryTags::MilitaryStructure))
		{
			return R::EActorRole::MilitaryStructure;
		}
		return R::EActorRole::Neutral;
	}
}
