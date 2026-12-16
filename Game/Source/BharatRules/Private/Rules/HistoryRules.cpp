// Copyright [Working title]. All rights reserved.

#include "Rules/HistoryRules.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <set>

namespace bharat::rules::history
{
	namespace
	{
		template <typename TEnum, std::size_t N>
		bool ParseFrom(std::string_view Text, TEnum& Out, const std::string_view (&Names)[N])
		{
			for (std::size_t Index = 0; Index < N; ++Index)
			{
				if (Names[Index] == Text)
				{
					Out = static_cast<TEnum>(Index);
					return true;
				}
			}
			return false;
		}

		std::string Lower(std::string_view Text)
		{
			std::string Result(Text);
			for (char& C : Result)
			{
				C = static_cast<char>(std::tolower(static_cast<unsigned char>(C)));
			}
			return Result;
		}

		const FHistoryPlace* FindPlace(const std::vector<FHistoryPlace>& Places, const std::string& Id)
		{
			for (const FHistoryPlace& Place : Places)
			{
				if (Place.Id == Id)
				{
					return &Place;
				}
			}
			return nullptr;
		}
	}

	bool ParsePlayability(std::string_view Text, EPlayability& Out)
	{
		// Exact strings of the dataset (Tools/DataBuild/validate.mjs PLAYABILITY).
		static const std::string_view Names[] = {"Playable mission", "Witness mission (no player violence)", "Lore only", "Visit + lore", "Exploration mission"};
		return ParseFrom(Text, Out, Names);
	}

	bool ParseSensitivity(std::string_view Text, ESensitivity& Out)
	{
		static const std::string_view Names[] = {"Low", "Medium", "High"};
		return ParseFrom(Text, Out, Names);
	}

	bool ParseEra(std::string_view Text, EEra& Out)
	{
		static const std::string_view Names[] = {"Ancient", "Medieval", "Colonial"};
		return ParseFrom(Text, Out, Names);
	}

	bool ParseMissionType(std::string_view Text, EMissionType& Out)
	{
		static const std::string_view Names[] = {"battle", "siege", "naval", "uprising", "nonviolent", "witness", "exploration", "story"};
		return ParseFrom(Text, Out, Names);
	}

	bool ParseSideKind(std::string_view Text, ESideKind& Out)
	{
		static const std::string_view Names[] = {"army", "navy", "state_force", "movement", "civilians"};
		return ParseFrom(Text, Out, Names);
	}

	bool ParseCharacterKind(std::string_view Text, ECharacterKind& Out)
	{
		static const std::string_view Names[] = {"historical", "fictional", "sacred_figure", "sikh_guru"};
		return ParseFrom(Text, Out, Names);
	}

	bool ParseDepiction(std::string_view Text, EDepiction& Out)
	{
		static const std::string_view Names[] = {"shown", "voice_only", "narration_only"};
		return ParseFrom(Text, Out, Names);
	}

	bool ParseObjectiveKind(std::string_view Text, EObjectiveKind& Out)
	{
		static const std::string_view Names[] = {"reach", "escort", "defend", "broadcast", "stealth_avoid", "gather", "speak", "witness", "interact", "defeat", "capture"};
		return ParseFrom(Text, Out, Names);
	}

	bool ParseTargetKind(std::string_view Text, ETargetKind& Out)
	{
		static const std::string_view Names[] = {"none", "location", "item", "ally", "enemy_army", "enemy_vessel", "military_structure", "civilian", "place_of_worship", "sacred_figure"};
		return ParseFrom(Text, Out, Names);
	}

	ERewardKind ParseRewardKind(std::string_view Text)
	{
		if (Text == "badge")
		{
			return ERewardKind::Badge;
		}
		if (Text == "guide_knowledge")
		{
			return ERewardKind::GuideKnowledge;
		}
		if (Text == "period_cosmetic")
		{
			return ERewardKind::PeriodCosmetic;
		}
		return ERewardKind::Forbidden;
	}

	FPlaceAllowance AllowanceFor(const FHistoryPlace& Place)
	{
		FPlaceAllowance Allowance;
		Allowance.bNeedsLegalAndCommunityReview = Place.Sensitivity != ESensitivity::Low;
		Allowance.bNeedsLocationCheck = !Place.bLocationExact;

		const bool bMissionPlayability = Place.Playability == EPlayability::PlayableMission || Place.Playability == EPlayability::WitnessMission
			|| Place.Playability == EPlayability::ExplorationMission;

		if (Place.Sensitivity == ESensitivity::High)
		{
			// CLAUDE.md hard stop: no gameplay beyond the data row. The plaque and lore stay.
			Allowance.bHardStop = bMissionPlayability;
			return Allowance;
		}

		switch (Place.Playability)
		{
		case EPlayability::PlayableMission:
			Allowance.bMissionAllowed = true;
			Allowance.bPlayerViolence = true;
			Allowance.bEitherSide = true;
			break;
		case EPlayability::WitnessMission:
			Allowance.bMissionAllowed = true;
			Allowance.bWitnessOnly = true;
			break;
		case EPlayability::ExplorationMission:
			Allowance.bMissionAllowed = true;
			break;
		case EPlayability::LoreOnly:
		case EPlayability::VisitAndLore:
			break;
		}
		return Allowance;
	}

	bool MissionTypeAllowsPlayerViolence(EMissionType Type)
	{
		switch (Type)
		{
		case EMissionType::Battle:
		case EMissionType::Siege:
		case EMissionType::Naval:
		case EMissionType::Uprising:
			return true;
		case EMissionType::NonViolent:
		case EMissionType::Witness:
		case EMissionType::Exploration:
		case EMissionType::Story:
			return false;
		}
		return false;
	}

	bool MissionTypeAllowedForPlayability(EMissionType Type, EPlayability Playability)
	{
		switch (Playability)
		{
		case EPlayability::PlayableMission:
			// Battles, sieges, naval fights, uprisings, non-violent movements and story missions. Not witness or exploration.
			return Type != EMissionType::Witness && Type != EMissionType::Exploration;
		case EPlayability::WitnessMission:
			return Type == EMissionType::Witness;
		case EPlayability::ExplorationMission:
			return Type == EMissionType::Exploration;
		case EPlayability::LoreOnly:
		case EPlayability::VisitAndLore:
			return false;
		}
		return false;
	}

	bool IsAlwaysProtected(EActorRole Role)
	{
		return Role == EActorRole::Civilian || Role == EActorRole::PlaceOfWorship || Role == EActorRole::SacredFigure;
	}

	bool CanDamage(EMissionType Type, EActorRole Instigator, EActorRole Target)
	{
		if (IsAlwaysProtected(Target) || Target == EActorRole::Neutral)
		{
			return false;
		}
		if (!MissionTypeAllowsPlayerViolence(Type))
		{
			// Non-violent, witness, exploration and story missions have no damage at all: suffering is shown in cutscenes.
			return false;
		}
		switch (Instigator)
		{
		case EActorRole::Player:
		case EActorRole::Ally:
			return Target == EActorRole::EnemyCombatant || Target == EActorRole::EnemyVessel || Target == EActorRole::MilitaryStructure;
		case EActorRole::EnemyCombatant:
		case EActorRole::EnemyVessel:
			return Target == EActorRole::Player || Target == EActorRole::Ally || Target == EActorRole::MilitaryStructure;
		case EActorRole::SacredFigure:
		case EActorRole::Civilian:
		case EActorRole::PlaceOfWorship:
		case EActorRole::MilitaryStructure:
		case EActorRole::Neutral:
			return false;
		}
		return false;
	}

	bool IsDamageDealingObjective(EObjectiveKind Kind)
	{
		return Kind == EObjectiveKind::Defeat || Kind == EObjectiveKind::Capture;
	}

	bool IsLegitimateMilitaryTarget(ETargetKind Target)
	{
		return Target == ETargetKind::EnemyArmy || Target == ETargetKind::EnemyVessel || Target == ETargetKind::MilitaryStructure;
	}

	bool IsAllowedReward(ERewardKind Kind, std::string_view RewardId)
	{
		if (Kind == ERewardKind::Forbidden || RewardId.empty())
		{
			return false;
		}
		// Belt and braces: an id that looks like money or a weapon is refused even under an allowed kind.
		const std::string Id = Lower(RewardId);
		for (const std::string_view Bad : {"cash", "gold", "bank", "money", "weapon", "pistol", "revolver", "rifle", "gun", "ammo", "sword", "knife"})
		{
			if (Id.find(Bad) != std::string::npos)
			{
				return false;
			}
		}
		return true;
	}

	bool LabelNamesReligionOrCommunity(std::string_view Label)
	{
		const std::string Text = Lower(Label);
		static const std::string_view Terms[] = {"hindu", "muslim", "musalman", "islam", "islamic", "sikh", "christian", "buddhist", "jain", "parsi", "jew",
			"infidel", "kafir", "heathen", "pagan", "crusade", "jihad", "religion", "faith", "caste", "community", "believers"};
		for (const std::string_view Term : Terms)
		{
			std::size_t Position = Text.find(Term);
			while (Position != std::string::npos)
			{
				// Whole words only (a plural 's' allowed), so "Jewel" or "Faithful" in a name do not trip it.
				const bool bWordStart = Position == 0 || !std::isalpha(static_cast<unsigned char>(Text[Position - 1]));
				std::size_t End = Position + Term.size();
				if (End < Text.size() && Text[End] == 's')
				{
					++End;
				}
				const bool bWordEnd = End >= Text.size() || !std::isalpha(static_cast<unsigned char>(Text[End]));
				if (bWordStart && bWordEnd)
				{
					return true;
				}
				Position = Text.find(Term, Position + 1);
			}
		}
		return false;
	}

	double DistanceKm(double LatA, double LonA, double LatB, double LonB)
	{
		constexpr double Pi = 3.14159265358979323846;
		constexpr double EarthRadiusKm = 6371.0;
		const double ToRad = Pi / 180.0;
		const double DLat = (LatB - LatA) * ToRad;
		const double DLon = (LonB - LonA) * ToRad;
		const double A = std::sin(DLat / 2) * std::sin(DLat / 2) + std::cos(LatA * ToRad) * std::cos(LatB * ToRad) * std::sin(DLon / 2) * std::sin(DLon / 2);
		return 2.0 * EarthRadiusKm * std::atan2(std::sqrt(A), std::sqrt(1.0 - A));
	}

	bool HasProblem(const std::vector<FRuleProblem>& Problems, std::string_view Code)
	{
		return std::any_of(Problems.begin(), Problems.end(), [Code](const FRuleProblem& Problem) { return Problem.Code == Code; });
	}

	std::vector<FRuleProblem> ValidateMission(const FMissionSpec& Mission, const std::vector<FHistoryPlace>& Places)
	{
		std::vector<FRuleProblem> Problems;
		const auto Fail = [&Problems, &Mission](const char* Code, const std::string& Message)
		{
			Problems.push_back({Code, Mission.Id + ": " + Message});
		};

		const bool bViolence = MissionTypeAllowsPlayerViolence(Mission.Type);
		const bool bCombatType = bViolence;

		// Places: exist, not High (hard stop), playability permits this mission type, same era, year in range.
		if (Mission.PlaceIds.empty())
		{
			Fail("no_places", "a mission needs at least one dataset place");
		}
		bool bAnyMedium = false;
		bool bAnyApproximate = false;
		int MinYear = 0;
		int MaxYear = 0;
		bool bFirstPlace = true;
		std::vector<const FHistoryPlace*> MissionPlaces;
		for (const std::string& PlaceId : Mission.PlaceIds)
		{
			const FHistoryPlace* Place = FindPlace(Places, PlaceId);
			if (!Place)
			{
				Fail("unknown_place", "place " + PlaceId + " is not in the dataset");
				continue;
			}
			MissionPlaces.push_back(Place);
			const FPlaceAllowance Allowance = AllowanceFor(*Place);
			if (Place->Sensitivity == ESensitivity::High)
			{
				Fail("high_sensitivity_place", "place " + PlaceId + " is High sensitivity: no gameplay beyond its data row (CLAUDE.md hard stop)");
				continue;
			}
			if (!Allowance.bMissionAllowed)
			{
				Fail("place_not_a_mission", "place " + PlaceId + " is lore or visit only");
			}
			else if (!MissionTypeAllowedForPlayability(Mission.Type, Place->Playability))
			{
				Fail("type_not_allowed", "mission type is not allowed by the playability of " + PlaceId);
			}
			if (Place->Era != Mission.Era)
			{
				Fail("era_mismatch", "era differs from place " + PlaceId);
			}
			bAnyMedium = bAnyMedium || Place->Sensitivity == ESensitivity::Medium;
			bAnyApproximate = bAnyApproximate || !Place->bLocationExact;
			MinYear = bFirstPlace ? Place->Year : std::min(MinYear, Place->Year);
			MaxYear = bFirstPlace ? Place->Year : std::max(MaxYear, Place->Year);
			bFirstPlace = false;
		}
		if (!bFirstPlace && (Mission.Year < MinYear || Mission.Year > MaxYear))
		{
			Fail("year_mismatch", "year is outside its places' years");
		}
		if (bAnyMedium && !(Mission.bLegalReview && Mission.bCommunityReview))
		{
			Fail("review_flag_missing", "a Medium-sensitivity place needs the legal (BNS 196/299) and community review flags set");
		}
		if (bAnyApproximate && !Mission.bLocationCheck)
		{
			Fail("location_check_missing", "an Approximate place needs the location-check flag set");
		}

		// Party size and length.
		if (Mission.MaxPlayers < 1 || Mission.MaxPlayers > MaxPartySize)
		{
			Fail("party_size", "max players must be 1 to 8");
		}
		if (Mission.bFlagship && (Mission.DurationMinutesMin < 20 || Mission.DurationMinutesMax > 45 || Mission.DurationMinutesMin > Mission.DurationMinutesMax))
		{
			Fail("duration", "flagship missions last 20 to 45 minutes");
		}

		// Sides: armies with named commanders, never a religion or community.
		std::set<std::string> SideIds;
		int PlayableSides = 0;
		bool bAnyAttestedCommander = false;
		int ArmedSides = 0;
		for (const FMissionSide& Side : Mission.Sides)
		{
			SideIds.insert(Side.Id);
			if (LabelNamesReligionOrCommunity(Side.Name))
			{
				Fail("side_is_community", "side '" + Side.Name + "' is labelled by religion or community, not as an army");
			}
			const bool bArmed = Side.Kind == ESideKind::Army || Side.Kind == ESideKind::Navy || Side.Kind == ESideKind::StateForce;
			ArmedSides += bArmed ? 1 : 0;
			if (bArmed && Side.Commanders.empty())
			{
				Fail("side_without_commander", "side '" + Side.Name + "' needs named commanders");
			}
			for (const FMissionCommander& Commander : Side.Commanders)
			{
				bAnyAttestedCommander = bAnyAttestedCommander || (Commander.bAttested && !Commander.Name.empty());
				if (Commander.Name.empty())
				{
					Fail("commander_without_name", "a commander of '" + Side.Name + "' has no name or role label");
				}
			}
			if (Side.Motive.empty())
			{
				Fail("side_without_motive", "side '" + Side.Name + "' needs its real motives");
			}
			if (Side.bPlayable)
			{
				++PlayableSides;
				const bool bMilitary = Side.Kind == ESideKind::Army || Side.Kind == ESideKind::Navy;
				if (bCombatType && !bMilitary)
				{
					Fail("playable_side_not_army", "in a fighting mission the player plays a soldier of an army or navy, never a mob");
				}
				if (Mission.Type == EMissionType::Witness && Side.Kind != ESideKind::Civilians)
				{
					Fail("witness_side", "in a witness mission the player is among those who endured it");
				}
				if (Mission.Type == EMissionType::NonViolent && Side.Kind != ESideKind::Movement)
				{
					Fail("nonviolent_side", "in a non-violent mission the player belongs to the movement");
				}
				if (Side.Kind == ESideKind::StateForce && !bCombatType)
				{
					Fail("playable_state_force", "the player never plays the force that suppressed a non-violent movement or a witness event");
				}
			}
		}
		if (PlayableSides == 0)
		{
			Fail("no_playable_side", "a mission needs a playable side");
		}
		if (bCombatType && ArmedSides < 2)
		{
			Fail("combat_needs_two_armies", "a fighting mission is between two armies");
		}
		if (ArmedSides > 0 && !bAnyAttestedCommander)
		{
			Fail("no_attested_commander", "at least one commander must be a real, recorded person");
		}

		// Characters: sacred figures never playable and never fight; Sikh Gurus never shown or voiced.
		for (const FMissionCharacter& Character : Mission.Characters)
		{
			if ((Character.Kind == ECharacterKind::SacredFigure || Character.Kind == ECharacterKind::SikhGuru) && (Character.bPlayable || Character.bCombatant))
			{
				Fail("sacred_figure_active", Character.Name + " is a figure of worship: never playable and never fighting");
			}
			if (Character.Kind == ECharacterKind::SikhGuru && Character.Depiction != EDepiction::NarrationOnly)
			{
				Fail("sikh_guru_shown", "the Sikh Gurus are never shown in visual form");
			}
			if (Character.bCombatant && !bViolence)
			{
				Fail("combatant_in_nonviolent", Character.Name + " cannot fight in a mission without violence");
			}
		}

		// Objectives: a valid graph; damage only against armies, only where violence is allowed.
		std::set<std::string> ObjectiveIds;
		bool bAnyFinal = false;
		for (const FMissionObjective& Objective : Mission.Objectives)
		{
			if (!ObjectiveIds.insert(Objective.Id).second)
			{
				Fail("duplicate_objective", "objective " + Objective.Id + " is defined twice");
			}
			bAnyFinal = bAnyFinal || Objective.bFinal;
			if (IsDamageDealingObjective(Objective.Kind))
			{
				if (!bViolence)
				{
					Fail("damage_objective_forbidden", "objective " + Objective.Id + " deals damage in a mission without player violence");
				}
				if (!IsLegitimateMilitaryTarget(Objective.TargetKind))
				{
					Fail("illegitimate_target", "objective " + Objective.Id + " must target an army, vessel or military structure");
				}
			}
			if (Objective.TargetKind == ETargetKind::PlaceOfWorship && Objective.Kind != EObjectiveKind::Reach && Objective.Kind != EObjectiveKind::Witness
				&& Objective.Kind != EObjectiveKind::Speak)
			{
				Fail("worship_site_objective", "objective " + Objective.Id + " acts on a place of worship; they are safe zones");
			}
			if (Objective.TargetKind == ETargetKind::Civilian && (Objective.Kind == EObjectiveKind::Defeat || Objective.Kind == EObjectiveKind::Capture
				|| Objective.Kind == EObjectiveKind::StealthAvoid))
			{
				Fail("civilian_target", "civilians are never targets");
			}
		}
		if (Mission.Objectives.empty() || !bAnyFinal)
		{
			Fail("no_final_objective", "the objective graph needs a final objective");
		}
		for (const FMissionObjective& Objective : Mission.Objectives)
		{
			for (const std::string& Required : Objective.Requires)
			{
				if (!ObjectiveIds.count(Required))
				{
					Fail("unknown_prerequisite", "objective " + Objective.Id + " requires unknown " + Required);
				}
			}
		}
		// Cycle check: repeatedly resolve objectives whose prerequisites are resolved.
		{
			std::set<std::string> Resolved;
			bool bProgress = true;
			while (bProgress)
			{
				bProgress = false;
				for (const FMissionObjective& Objective : Mission.Objectives)
				{
					if (Resolved.count(Objective.Id))
					{
						continue;
					}
					const bool bReady = std::all_of(Objective.Requires.begin(), Objective.Requires.end(),
						[&Resolved, &ObjectiveIds](const std::string& Required) { return Resolved.count(Required) > 0 || !ObjectiveIds.count(Required); });
					if (bReady)
					{
						Resolved.insert(Objective.Id);
						bProgress = true;
					}
				}
			}
			if (Resolved.size() != ObjectiveIds.size())
			{
				Fail("objective_cycle", "the objective graph has a cycle");
			}
		}

		// Checkpoints.
		if (Mission.CheckpointAfter.empty())
		{
			Fail("no_checkpoints", "missions of 20-45 minutes have checkpoints");
		}
		for (const std::string& After : Mission.CheckpointAfter)
		{
			if (!ObjectiveIds.count(After))
			{
				Fail("checkpoint_unknown_objective", "checkpoint after unknown objective " + After);
			}
		}

		// Loadouts: no weapons for anyone the player can be in a mission without violence.
		for (const FMissionLoadout& Loadout : Mission.Loadouts)
		{
			if (!SideIds.count(Loadout.SideId))
			{
				Fail("loadout_unknown_side", "loadout for unknown side " + Loadout.SideId);
				continue;
			}
			const auto Side = std::find_if(Mission.Sides.begin(), Mission.Sides.end(), [&Loadout](const FMissionSide& S) { return S.Id == Loadout.SideId; });
			if (!bViolence && Side != Mission.Sides.end() && Side->bPlayable && !Loadout.Weapons.empty())
			{
				Fail("weapons_in_nonviolent", "the player's loadout has weapons in a mission without player violence");
			}
		}
		for (const FMissionSide& Side : Mission.Sides)
		{
			if (Side.bPlayable && std::none_of(Mission.Loadouts.begin(), Mission.Loadouts.end(), [&Side](const FMissionLoadout& L) { return L.SideId == Side.Id; }))
			{
				Fail("playable_side_without_loadout", "playable side " + Side.Id + " needs a period loadout");
			}
		}

		// Rewards: badges, guide knowledge, period cosmetics only.
		if (Mission.Rewards.empty())
		{
			Fail("no_rewards", "a mission awards at least a badge");
		}
		for (const FMissionReward& Reward : Mission.Rewards)
		{
			if (!IsAllowedReward(ParseRewardKind(Reward.Kind), Reward.Id))
			{
				Fail("forbidden_reward", "reward " + Reward.Kind + ":" + Reward.Id + " is not a badge, guide knowledge or period cosmetic");
			}
		}

		// Realism: languages with subtitles, the real season, the real outcome, sources and disagreements.
		if (Mission.SpokenLanguages.empty() || std::find(Mission.SubtitleLanguages.begin(), Mission.SubtitleLanguages.end(), "en") == Mission.SubtitleLanguages.end())
		{
			Fail("languages", "period languages with English subtitles at least");
		}
		if (Mission.WeatherSeason.empty())
		{
			Fail("weather", "the real weather of the season is required");
		}
		if (!Mission.bOutcomeLocked || Mission.HistoricalOutcome.empty())
		{
			Fail("outcome_not_locked", "the battle ends the way it really ended");
		}
		if (Mission.SourceCount < 2)
		{
			Fail("sources", "the What really happened screen names at least two main sources");
		}
		if (Mission.DisagreementCount < 1)
		{
			Fail("disagreements", "the What really happened screen notes where historians disagree");
		}

		// Ending at the real site today (every flagship; every mission that declares an ending is checked the same way).
		if (Mission.bFlagship || !Mission.EndingPlaceId.empty())
		{
			if (Mission.EndingSiteToday.empty() || Mission.EndingPlaceId.empty())
			{
				Fail("no_ending_site", "the mission ends at the real site as it is today");
			}
			else if (std::find(Mission.PlaceIds.begin(), Mission.PlaceIds.end(), Mission.EndingPlaceId) == Mission.PlaceIds.end())
			{
				Fail("ending_place_not_in_mission", "the ending place must be one of the mission's places");
			}
			else if (const FHistoryPlace* EndPlace = FindPlace(Places, Mission.EndingPlaceId))
			{
				if (DistanceKm(EndPlace->Lat, EndPlace->Lon, Mission.EndingLat, Mission.EndingLon) > MaxEndingDistanceKm)
				{
					Fail("ending_far_from_site", "the ending point is not at the real site");
				}
			}
		}
		return Problems;
	}

	FMissionResult ResolveMission(const std::string& HistoricalOutcome, int OptionalObjectivesDone, int CheckpointRestarts, int Detections, const FScoringConfig& Config)
	{
		FMissionResult Result;
		Result.Outcome = HistoricalOutcome;
		const int Raw = Config.BasePoints + Config.PointsPerOptionalObjective * std::max(0, OptionalObjectivesDone)
			- Config.PenaltyPerCheckpointRestart * std::max(0, CheckpointRestarts) - Config.PenaltyPerDetection * std::max(0, Detections);
		Result.Score = std::clamp(Raw, 0, Config.MaxScore);
		return Result;
	}

	bool QuizPassed(int Correct, int Total, int PassPercent)
	{
		if (Total <= 0 || Correct < 0 || Correct > Total)
		{
			return false;
		}
		return Correct * 100 >= PassPercent * Total;
	}
}
