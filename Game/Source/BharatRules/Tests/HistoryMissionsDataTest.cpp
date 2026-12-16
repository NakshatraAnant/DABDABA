// Copyright [Working title]. All rights reserved.
//
// Every row of data/tables/history_missions.json against the history rules (via the generated HistoryMissionsData.h).

#include "BharatTest.h"
#include "HistoryDatasetData.h"
#include "HistoryMissionsData.h"
#include "Rules/HistoryRules.h"

#include <set>

using namespace bharat::rules::history;
using bharat::test::history_data::FlagshipNumbers;
using bharat::test::history_data::Missions;
using bharat::test::history_data::Places;

namespace
{
	const FMissionSpec* FindMission(const char* Id)
	{
		for (const FMissionSpec& Mission : Missions())
		{
			if (Mission.Id == Id)
			{
				return &Mission;
			}
		}
		return nullptr;
	}
}

BHARAT_TEST(HistoryMissionsData, EveryRowPassesTheRules)
{
	BHARAT_CHECK(!Missions().empty());
	for (const FMissionSpec& Mission : Missions())
	{
		const std::vector<FRuleProblem> Problems = ValidateMission(Mission, Places());
		for (const FRuleProblem& Problem : Problems)
		{
			std::fprintf(stderr, "    %s [%s]\n", Problem.Message.c_str(), Problem.Code.c_str());
		}
		BHARAT_CHECK(Problems.empty());
	}
}

BHARAT_TEST(HistoryMissionsData, AllTwelveFlagshipsArePresent)
{
	BHARAT_CHECK(FlagshipNumbers() == std::vector<int>({1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12}));
	std::set<std::string> Ids;
	for (const FMissionSpec& Mission : Missions())
	{
		BHARAT_CHECK(Ids.insert(Mission.Id).second);
	}
}

BHARAT_TEST(HistoryMissionsData, FlagshipPlacesMatchTheDesign)
{
	const std::pair<const char*, std::vector<std::string>> Expected[] = {
		{"flagship_01_kalinga", {"H012"}},
		{"flagship_02_chola_fleet", {"H037"}},
		{"flagship_03_tarain", {"H040", "H041"}},
		{"flagship_04_first_panipat", {"H052"}},
		{"flagship_05_haldighati", {"H061"}},
		{"flagship_06_saraighat", {"H075"}},
		{"flagship_07_pratapgad_sinhagad", {"H072", "H074"}},
		{"flagship_08_plassey", {"H085"}},
		{"flagship_09_seringapatam", {"H090"}},
		{"flagship_10_jhansi", {"H107"}},
		{"flagship_11_dandi", {"H120"}},
		{"flagship_12_kohima_ina", {"H125", "H123"}}};
	for (const auto& [Id, PlaceIds] : Expected)
	{
		const FMissionSpec* Mission = FindMission(Id);
		BHARAT_CHECK(Mission != nullptr);
		if (Mission)
		{
			BHARAT_CHECK(Mission->PlaceIds == PlaceIds);
			BHARAT_CHECK(Mission->bFlagship);
		}
	}
}

BHARAT_TEST(HistoryMissionsData, QuitIndiaIsNonViolent)
{
	const FMissionSpec* Mission = FindMission("quit_india_radio_1942");
	BHARAT_CHECK(Mission != nullptr);
	if (!Mission)
	{
		return;
	}
	BHARAT_CHECK(Mission->PlaceIds == std::vector<std::string>({"H122"}));
	BHARAT_CHECK(Mission->Type == EMissionType::NonViolent);
	BHARAT_CHECK(!MissionTypeAllowsPlayerViolence(Mission->Type));
	for (const FMissionObjective& Objective : Mission->Objectives)
	{
		BHARAT_CHECK(!IsDamageDealingObjective(Objective.Kind));
	}
	for (const FMissionSide& Side : Mission->Sides)
	{
		if (!Side.bPlayable)
		{
			continue;
		}
		for (const FMissionLoadout& Loadout : Mission->Loadouts)
		{
			if (Loadout.SideId == Side.Id)
			{
				BHARAT_CHECK(Loadout.Weapons.empty());
			}
		}
	}
	// It uses every objective kind its mechanics need: gather, stealth, broadcast, escort, speak, witness, reach.
	std::set<int> Kinds;
	for (const FMissionObjective& Objective : Mission->Objectives)
	{
		Kinds.insert(static_cast<int>(Objective.Kind));
	}
	for (const EObjectiveKind Kind : {EObjectiveKind::Reach, EObjectiveKind::Escort, EObjectiveKind::Broadcast, EObjectiveKind::StealthAvoid,
			 EObjectiveKind::Gather, EObjectiveKind::Speak, EObjectiveKind::Witness})
	{
		BHARAT_CHECK(Kinds.count(static_cast<int>(Kind)) == 1);
	}
	BHARAT_CHECK_EQ(Mission->EndingPlaceId, std::string("H122"));
}

BHARAT_TEST(HistoryMissionsData, RewardsNeverCashOrWeapons)
{
	for (const FMissionSpec& Mission : Missions())
	{
		BHARAT_CHECK(!Mission.Rewards.empty());
		for (const FMissionReward& Reward : Mission.Rewards)
		{
			BHARAT_CHECK(IsAllowedReward(ParseRewardKind(Reward.Kind), Reward.Id));
		}
	}
}

BHARAT_TEST(HistoryMissionsData, QuitIndiaMechanicsComeFromData)
{
	const FRadioConfig Radio = bharat::test::history_data::QuitIndiaRadio();
	BHARAT_CHECK_NEAR(Radio.TargetWavelengthM, 42.34, 1e-9);
	BHARAT_CHECK_EQ(Radio.PartsRequired, 4);
	BHARAT_CHECK(Radio.SegmentSeconds > 0.0);
	const FDirectionFindingConfig Df = bharat::test::history_data::QuitIndiaDirectionFinding();
	BHARAT_CHECK(Df.VanCount >= 2);
	BHARAT_CHECK(Df.FixRadiusM > 0.0);
	const FStealthConfig Stealth = bharat::test::history_data::QuitIndiaStealth();
	BHARAT_CHECK(Stealth.QuestionThreshold < Stealth.SearchThreshold);
}
