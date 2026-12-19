// Copyright DABDABA. All rights reserved.
//
// Mission validation and runtime policy rules. Each negative case breaks one rule of docs/05 on an otherwise valid
// mission and checks the validator names it.

#include "DabdabaTest.h"
#include "HistoryDatasetData.h"
#include "Rules/HistoryRules.h"

using namespace dabdaba::rules::history;
using dabdaba::test::history_data::Places;

namespace
{
	/** A valid two-army battle at Haldighati (H061, Medium, Approximate). */
	FMissionSpec ValidBattle()
	{
		FMissionSpec M;
		M.Id = "test_battle";
		M.PlaceIds = {"H061"};
		M.Type = EMissionType::Battle;
		M.Era = EEra::Medieval;
		M.Year = 1576;
		M.bFlagship = true;
		M.MaxPlayers = 8;
		M.DurationMinutesMin = 30;
		M.DurationMinutesMax = 40;
		M.Sides = {
			{"a", "Army of Mewar", ESideKind::Army, true, {{"Maharana Pratap", true}}, "Independence"},
			{"b", "Mughal army", ESideKind::Army, true, {{"Raja Man Singh", true}}, "Expansion"}};
		M.Characters = {{"pratap", "Maharana Pratap", ECharacterKind::Historical, EDepiction::Shown, false, true}};
		M.Objectives = {
			{"o1", EObjectiveKind::Reach, ETargetKind::Location, {}, false, false},
			{"o2", EObjectiveKind::Defeat, ETargetKind::EnemyArmy, {"o1"}, false, false},
			{"o3", EObjectiveKind::Reach, ETargetKind::Location, {"o2"}, true, false}};
		M.CheckpointAfter = {"o1"};
		M.Loadouts = {{"a", {"lance"}}, {"b", {"sword"}}};
		M.Rewards = {{"badge", "badge_test"}, {"period_cosmetic", "cos_period_mewar_pagri"}};
		M.SpokenLanguages = {"Mewari"};
		M.SubtitleLanguages = {"en", "hi"};
		M.WeatherSeason = "June heat";
		M.HistoricalOutcome = "Mughal army held the field";
		M.bOutcomeLocked = true;
		M.SourceCount = 2;
		M.DisagreementCount = 1;
		M.EndingPlaceId = "H061";
		M.EndingSiteToday = "Haldighati pass today";
		M.EndingLat = 24.892;
		M.EndingLon = 73.698;
		M.bLegalReview = true;
		M.bCommunityReview = true;
		M.bLocationCheck = true;
		return M;
	}

	/** A valid non-violent mission at Dandi (H120, Low, Exact). */
	FMissionSpec ValidNonViolent()
	{
		FMissionSpec M = ValidBattle();
		M.Id = "test_march";
		M.PlaceIds = {"H120"};
		M.Type = EMissionType::NonViolent;
		M.Era = EEra::Colonial;
		M.Year = 1930;
		M.Sides = {
			{"m", "Salt satyagrahis", ESideKind::Movement, true, {{"Mahatma Gandhi", true}}, "Break the salt law"},
			{"g", "Government of the Bombay Presidency", ESideKind::StateForce, false, {{"Lord Irwin", true}}, "Enforce the law"}};
		M.Characters = {{"gandhi", "Mahatma Gandhi", ECharacterKind::Historical, EDepiction::Shown, false, false}};
		M.Objectives = {
			{"o1", EObjectiveKind::Reach, ETargetKind::Location, {}, false, false},
			{"o2", EObjectiveKind::Gather, ETargetKind::Item, {"o1"}, true, false}};
		M.Loadouts = {{"m", {}}, {"g", {"lathi"}}};
		M.EndingPlaceId = "H120";
		M.EndingLat = 21.328;
		M.EndingLon = 72.627;
		M.bLegalReview = false;
		M.bCommunityReview = false;
		M.bLocationCheck = false;
		return M;
	}

	bool Fails(const FMissionSpec& Mission, const char* Code)
	{
		return HasProblem(ValidateMission(Mission, Places()), Code);
	}
}

DABDABA_TEST(HistoryRules, ValidMissionsPass)
{
	const auto BattleProblems = ValidateMission(ValidBattle(), Places());
	for (const FRuleProblem& Problem : BattleProblems)
	{
		std::fprintf(stderr, "    %s\n", Problem.Message.c_str());
	}
	DABDABA_CHECK(BattleProblems.empty());
	DABDABA_CHECK(ValidateMission(ValidNonViolent(), Places()).empty());
}

DABDABA_TEST(HistoryRules, HighSensitivityPlaceIsAHardStop)
{
	FMissionSpec M = ValidBattle();
	M.PlaceIds = {"H059"}; // Siege of Chittorgarh 1567-68, High
	M.Year = 1567;
	M.EndingPlaceId = "H059";
	DABDABA_CHECK(Fails(M, "high_sensitivity_place"));
}

DABDABA_TEST(HistoryRules, LoreAndVisitRowsGetNoMission)
{
	FMissionSpec M = ValidBattle();
	M.PlaceIds = {"H067"}; // Taj Mahal, Visit + lore
	M.Year = 1632;
	DABDABA_CHECK(Fails(M, "place_not_a_mission"));
	M.PlaceIds = {"H999"};
	DABDABA_CHECK(Fails(M, "unknown_place"));
}

DABDABA_TEST(HistoryRules, WitnessAndExplorationRowsAllowNoCombat)
{
	FMissionSpec Witness = ValidBattle();
	Witness.PlaceIds = {"H121"}; // Dharasana, Witness, Medium
	Witness.Era = EEra::Colonial;
	Witness.Year = 1930;
	DABDABA_CHECK(Fails(Witness, "type_not_allowed"));

	FMissionSpec Exploration = ValidBattle();
	Exploration.PlaceIds = {"H047"}; // Hampi, Exploration
	Exploration.Year = 1336;
	DABDABA_CHECK(Fails(Exploration, "type_not_allowed"));
}

DABDABA_TEST(HistoryRules, EnemiesAreArmiesNotCommunities)
{
	FMissionSpec M = ValidBattle();
	M.Sides[1].Name = "The Muslims";
	DABDABA_CHECK(Fails(M, "side_is_community"));
	M = ValidBattle();
	M.Sides[0].Name = "Hindu warriors";
	DABDABA_CHECK(Fails(M, "side_is_community"));
	M = ValidBattle();
	M.Sides[1].Commanders.clear();
	DABDABA_CHECK(Fails(M, "side_without_commander"));
	M = ValidBattle();
	M.Sides[1].Motive.clear();
	DABDABA_CHECK(Fails(M, "side_without_motive"));
	M = ValidBattle();
	M.Sides[0].Commanders[0].bAttested = false;
	M.Sides[1].Commanders[0].bAttested = false;
	DABDABA_CHECK(Fails(M, "no_attested_commander"));

	DABDABA_CHECK(!LabelNamesReligionOrCommunity("Jewellers' guild militia"));
	DABDABA_CHECK(!LabelNamesReligionOrCommunity("Faithful guards of the fort"));
	DABDABA_CHECK(LabelNamesReligionOrCommunity("christians of the coast"));
	DABDABA_CHECK(LabelNamesReligionOrCommunity("Sikh soldiers"));
}

DABDABA_TEST(HistoryRules, PlayableSideIsAnArmyInFightingMissions)
{
	FMissionSpec M = ValidBattle();
	M.Sides[0].Kind = ESideKind::Civilians;
	DABDABA_CHECK(Fails(M, "playable_side_not_army"));
	M = ValidBattle();
	M.Sides[0].bPlayable = false;
	M.Sides[1].bPlayable = false;
	DABDABA_CHECK(Fails(M, "no_playable_side"));
	M = ValidNonViolent();
	M.Sides[1].bPlayable = true;
	DABDABA_CHECK(Fails(M, "playable_state_force"));
}

DABDABA_TEST(HistoryRules, SacredFiguresNeverPlayableOrFighting)
{
	FMissionSpec M = ValidBattle();
	M.Characters.push_back({"deity", "A deity", ECharacterKind::SacredFigure, EDepiction::Shown, true, false});
	DABDABA_CHECK(Fails(M, "sacred_figure_active"));
	M = ValidBattle();
	M.Characters.push_back({"deity", "A deity", ECharacterKind::SacredFigure, EDepiction::Shown, false, true});
	DABDABA_CHECK(Fails(M, "sacred_figure_active"));
	M = ValidBattle();
	M.Characters.push_back({"guru", "A Sikh Guru", ECharacterKind::SikhGuru, EDepiction::VoiceOnly, false, false});
	DABDABA_CHECK(Fails(M, "sikh_guru_shown"));
	M = ValidBattle();
	M.Characters.push_back({"guru", "A Sikh Guru", ECharacterKind::SikhGuru, EDepiction::NarrationOnly, false, false});
	DABDABA_CHECK(!Fails(M, "sikh_guru_shown"));
}

DABDABA_TEST(HistoryRules, CiviliansAndWorshipSitesAreNeverTargets)
{
	FMissionSpec M = ValidBattle();
	M.Objectives[1].TargetKind = ETargetKind::Civilian;
	DABDABA_CHECK(Fails(M, "illegitimate_target"));
	DABDABA_CHECK(Fails(M, "civilian_target"));
	M = ValidBattle();
	M.Objectives[1].TargetKind = ETargetKind::PlaceOfWorship;
	DABDABA_CHECK(Fails(M, "illegitimate_target"));
	DABDABA_CHECK(Fails(M, "worship_site_objective"));
	M = ValidBattle();
	M.Objectives[1].Kind = EObjectiveKind::Interact;
	M.Objectives[1].TargetKind = ETargetKind::PlaceOfWorship;
	DABDABA_CHECK(Fails(M, "worship_site_objective"));
}

DABDABA_TEST(HistoryRules, NonViolentMissionsHaveNoDamageAndNoWeapons)
{
	FMissionSpec M = ValidNonViolent();
	M.Objectives.push_back({"fight", EObjectiveKind::Defeat, ETargetKind::EnemyArmy, {"o1"}, false, false});
	DABDABA_CHECK(Fails(M, "damage_objective_forbidden"));
	M = ValidNonViolent();
	M.Loadouts[0].Weapons = {"pistol"};
	DABDABA_CHECK(Fails(M, "weapons_in_nonviolent"));
	M = ValidNonViolent();
	M.Characters[0].bCombatant = true;
	DABDABA_CHECK(Fails(M, "combatant_in_nonviolent"));
}

DABDABA_TEST(HistoryRules, RewardsAreBadgesKnowledgeAndCosmeticsOnly)
{
	FMissionSpec M = ValidBattle();
	M.Rewards.push_back({"cash", "cash_5000"});
	DABDABA_CHECK(Fails(M, "forbidden_reward"));
	M = ValidBattle();
	M.Rewards.push_back({"weapon", "talwar"});
	DABDABA_CHECK(Fails(M, "forbidden_reward"));
	M = ValidBattle();
	M.Rewards.push_back({"period_cosmetic", "gold_bar"});
	DABDABA_CHECK(Fails(M, "forbidden_reward"));
	M = ValidBattle();
	M.Rewards.clear();
	DABDABA_CHECK(Fails(M, "no_rewards"));

	DABDABA_CHECK(IsAllowedReward(ERewardKind::Badge, "badge_dandi"));
	DABDABA_CHECK(IsAllowedReward(ERewardKind::GuideKnowledge, "guide_h120"));
	DABDABA_CHECK(IsAllowedReward(ERewardKind::PeriodCosmetic, "cos_period_1930_satyagrahi"));
	DABDABA_CHECK(!IsAllowedReward(ParseRewardKind("gold"), "gold_100"));
	DABDABA_CHECK(!IsAllowedReward(ParseRewardKind("item"), "bandage"));
	DABDABA_CHECK(!IsAllowedReward(ERewardKind::PeriodCosmetic, "revolver_skin"));
}

DABDABA_TEST(HistoryRules, FlagshipsEndAtTheRealSiteToday)
{
	FMissionSpec M = ValidBattle();
	M.EndingSiteToday.clear();
	DABDABA_CHECK(Fails(M, "no_ending_site"));
	M = ValidBattle();
	M.EndingPlaceId = "H052";
	DABDABA_CHECK(Fails(M, "ending_place_not_in_mission"));
	M = ValidBattle();
	M.EndingLat = 28.6;
	M.EndingLon = 77.2; // Delhi, hundreds of km away
	DABDABA_CHECK(Fails(M, "ending_far_from_site"));
}

DABDABA_TEST(HistoryRules, OutcomeMatchesHistory)
{
	FMissionSpec M = ValidBattle();
	M.bOutcomeLocked = false;
	DABDABA_CHECK(Fails(M, "outcome_not_locked"));

	// Players do better or worse in their part; the event always ends as it ended.
	const FMissionResult Great = ResolveMission("Mughal army held the field", 3, 0, 0);
	const FMissionResult Poor = ResolveMission("Mughal army held the field", 0, 6, 10);
	DABDABA_CHECK_EQ(Great.Outcome, std::string("Mughal army held the field"));
	DABDABA_CHECK_EQ(Poor.Outcome, Great.Outcome);
	DABDABA_CHECK_EQ(Great.Score, 90);
	DABDABA_CHECK_EQ(Poor.Score, 0);
	DABDABA_CHECK_EQ(ResolveMission("x", 10, 0, 0).Score, 100);
}

DABDABA_TEST(HistoryRules, ReviewSourcesAndRealismFlags)
{
	FMissionSpec M = ValidBattle();
	M.bLegalReview = false;
	DABDABA_CHECK(Fails(M, "review_flag_missing"));
	M = ValidBattle();
	M.bLocationCheck = false;
	DABDABA_CHECK(Fails(M, "location_check_missing"));
	M = ValidBattle();
	M.SourceCount = 1;
	DABDABA_CHECK(Fails(M, "sources"));
	M = ValidBattle();
	M.DisagreementCount = 0;
	DABDABA_CHECK(Fails(M, "disagreements"));
	M = ValidBattle();
	M.SubtitleLanguages = {"hi"};
	DABDABA_CHECK(Fails(M, "languages"));
	M = ValidBattle();
	M.WeatherSeason.clear();
	DABDABA_CHECK(Fails(M, "weather"));
	M = ValidBattle();
	M.Era = EEra::Colonial;
	DABDABA_CHECK(Fails(M, "era_mismatch"));
	M = ValidBattle();
	M.Year = 1600;
	DABDABA_CHECK(Fails(M, "year_mismatch"));
}

DABDABA_TEST(HistoryRules, PartyGraphAndCheckpoints)
{
	FMissionSpec M = ValidBattle();
	M.MaxPlayers = 9;
	DABDABA_CHECK(Fails(M, "party_size"));
	M = ValidBattle();
	M.DurationMinutesMax = 60;
	DABDABA_CHECK(Fails(M, "duration"));
	M = ValidBattle();
	M.Objectives[0].Requires = {"o3"};
	DABDABA_CHECK(Fails(M, "objective_cycle"));
	M = ValidBattle();
	M.Objectives[1].Requires = {"missing"};
	DABDABA_CHECK(Fails(M, "unknown_prerequisite"));
	M = ValidBattle();
	M.Objectives[2].bFinal = false;
	DABDABA_CHECK(Fails(M, "no_final_objective"));
	M = ValidBattle();
	M.CheckpointAfter.clear();
	DABDABA_CHECK(Fails(M, "no_checkpoints"));
	M = ValidBattle();
	M.CheckpointAfter = {"nope"};
	DABDABA_CHECK(Fails(M, "checkpoint_unknown_objective"));
	M = ValidBattle();
	M.Loadouts = {{"a", {"lance"}}};
	DABDABA_CHECK(Fails(M, "playable_side_without_loadout"));
}

DABDABA_TEST(HistoryRules, DamagePolicyMatrix)
{
	// Fighting missions: players and allies hit armies, their vessels and military structures only.
	DABDABA_CHECK(CanDamage(EMissionType::Battle, EActorRole::Player, EActorRole::EnemyCombatant));
	DABDABA_CHECK(CanDamage(EMissionType::Naval, EActorRole::Player, EActorRole::EnemyVessel));
	DABDABA_CHECK(CanDamage(EMissionType::Siege, EActorRole::Ally, EActorRole::MilitaryStructure));
	DABDABA_CHECK(CanDamage(EMissionType::Siege, EActorRole::EnemyCombatant, EActorRole::Player));
	DABDABA_CHECK(!CanDamage(EMissionType::Battle, EActorRole::Player, EActorRole::Player));
	DABDABA_CHECK(!CanDamage(EMissionType::Battle, EActorRole::EnemyCombatant, EActorRole::EnemyCombatant));
	DABDABA_CHECK(!CanDamage(EMissionType::Battle, EActorRole::Player, EActorRole::Neutral));
	// Non-violent, witness, exploration and story missions: nothing at all.
	for (const EMissionType Type : {EMissionType::NonViolent, EMissionType::Witness, EMissionType::Exploration, EMissionType::Story})
	{
		DABDABA_CHECK(!CanDamage(Type, EActorRole::Player, EActorRole::EnemyCombatant));
		DABDABA_CHECK(!CanDamage(Type, EActorRole::EnemyCombatant, EActorRole::Player));
	}
	DABDABA_CHECK(IsAlwaysProtected(EActorRole::Civilian));
	DABDABA_CHECK(IsAlwaysProtected(EActorRole::PlaceOfWorship));
	DABDABA_CHECK(IsAlwaysProtected(EActorRole::SacredFigure));
	DABDABA_CHECK(!IsAlwaysProtected(EActorRole::EnemyCombatant));
}

DABDABA_TEST(HistoryRules, ParsersAndQuiz)
{
	EPlayability Playability{};
	DABDABA_CHECK(ParsePlayability("Witness mission (no player violence)", Playability));
	DABDABA_CHECK(Playability == EPlayability::WitnessMission);
	DABDABA_CHECK(!ParsePlayability("Playable", Playability));
	EMissionType Type{};
	DABDABA_CHECK(ParseMissionType("nonviolent", Type) && Type == EMissionType::NonViolent);
	EObjectiveKind Kind{};
	DABDABA_CHECK(ParseObjectiveKind("stealth_avoid", Kind) && Kind == EObjectiveKind::StealthAvoid);
	ETargetKind Target{};
	DABDABA_CHECK(ParseTargetKind("place_of_worship", Target) && Target == ETargetKind::PlaceOfWorship);
	DABDABA_CHECK(ParseRewardKind("cash") == ERewardKind::Forbidden);

	DABDABA_CHECK(QuizPassed(3, 4, 75));
	DABDABA_CHECK(!QuizPassed(2, 4, 75));
	DABDABA_CHECK(QuizPassed(2, 3, 66));
	DABDABA_CHECK(!QuizPassed(5, 4, 75));
	DABDABA_CHECK(!QuizPassed(0, 0, 75));
	DABDABA_CHECK_NEAR(DistanceKm(18.962, 72.81, 18.962, 72.81), 0.0, 1e-9);
	DABDABA_CHECK_NEAR(DistanceKm(28.6139, 77.2090, 19.0760, 72.8777), 1150.0, 15.0);
}
