// Copyright DABDABA. All rights reserved.
//
// Every row of data/tables/history_missions.json against the history rules (via the generated HistoryMissionsData.h).

#include "DabdabaTest.h"
#include "HistoryDatasetData.h"
#include "HistoryMissionsData.h"
#include "Rules/HistoryRules.h"

#include <set>

using namespace dabdaba::rules::history;
using dabdaba::test::history_data::FlagshipNumbers;
using dabdaba::test::history_data::Missions;
using dabdaba::test::history_data::Places;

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

DABDABA_TEST(HistoryMissionsData, EveryRowPassesTheRules)
{
	DABDABA_CHECK(!Missions().empty());
	for (const FMissionSpec& Mission : Missions())
	{
		const std::vector<FRuleProblem> Problems = ValidateMission(Mission, Places());
		for (const FRuleProblem& Problem : Problems)
		{
			std::fprintf(stderr, "    %s [%s]\n", Problem.Message.c_str(), Problem.Code.c_str());
		}
		DABDABA_CHECK(Problems.empty());
	}
}

DABDABA_TEST(HistoryMissionsData, AllTwelveFlagshipsArePresent)
{
	DABDABA_CHECK(FlagshipNumbers() == std::vector<int>({1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12}));
	std::set<std::string> Ids;
	for (const FMissionSpec& Mission : Missions())
	{
		DABDABA_CHECK(Ids.insert(Mission.Id).second);
	}
}

DABDABA_TEST(HistoryMissionsData, FlagshipPlacesMatchTheDesign)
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
		DABDABA_CHECK(Mission != nullptr);
		if (Mission)
		{
			DABDABA_CHECK(Mission->PlaceIds == PlaceIds);
			DABDABA_CHECK(Mission->bFlagship);
		}
	}
}

DABDABA_TEST(HistoryMissionsData, QuitIndiaIsNonViolent)
{
	const FMissionSpec* Mission = FindMission("quit_india_radio_1942");
	DABDABA_CHECK(Mission != nullptr);
	if (!Mission)
	{
		return;
	}
	DABDABA_CHECK(Mission->PlaceIds == std::vector<std::string>({"H122"}));
	DABDABA_CHECK(Mission->Type == EMissionType::NonViolent);
	DABDABA_CHECK(!MissionTypeAllowsPlayerViolence(Mission->Type));
	for (const FMissionObjective& Objective : Mission->Objectives)
	{
		DABDABA_CHECK(!IsDamageDealingObjective(Objective.Kind));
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
				DABDABA_CHECK(Loadout.Weapons.empty());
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
		DABDABA_CHECK(Kinds.count(static_cast<int>(Kind)) == 1);
	}
	DABDABA_CHECK_EQ(Mission->EndingPlaceId, std::string("H122"));
}

DABDABA_TEST(HistoryMissionsData, RewardsNeverCashOrWeapons)
{
	for (const FMissionSpec& Mission : Missions())
	{
		DABDABA_CHECK(!Mission.Rewards.empty());
		for (const FMissionReward& Reward : Mission.Rewards)
		{
			DABDABA_CHECK(IsAllowedReward(ParseRewardKind(Reward.Kind), Reward.Id));
		}
	}
}

DABDABA_TEST(HistoryMissionsData, QuitIndiaMechanicsComeFromData)
{
	const FRadioConfig Radio = dabdaba::test::history_data::QuitIndiaRadio();
	DABDABA_CHECK_NEAR(Radio.TargetWavelengthM, 42.34, 1e-9);
	DABDABA_CHECK_EQ(Radio.PartsRequired, 4);
	DABDABA_CHECK(Radio.SegmentSeconds > 0.0);
	const FDirectionFindingConfig Df = dabdaba::test::history_data::QuitIndiaDirectionFinding();
	DABDABA_CHECK(Df.VanCount >= 2);
	DABDABA_CHECK(Df.FixRadiusM > 0.0);
	const FStealthConfig Stealth = dabdaba::test::history_data::QuitIndiaStealth();
	DABDABA_CHECK(Stealth.QuestionThreshold < Stealth.SearchThreshold);
}
