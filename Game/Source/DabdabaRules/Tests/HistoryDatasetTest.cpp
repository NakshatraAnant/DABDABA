// Copyright DABDABA. All rights reserved.
//
// Playability and sensitivity rules over all 128 rows of data/india_history_places.json (docs/05_History_and_heritage.md).

#include "DabdabaTest.h"
#include "HistoryDatasetData.h"
#include "Rules/HistoryRules.h"

#include <set>
#include <string>

using namespace dabdaba::rules::history;
using dabdaba::test::history_data::Places;

namespace
{
	const EMissionType AllTypes[] = {EMissionType::Battle, EMissionType::Siege, EMissionType::Naval, EMissionType::Uprising, EMissionType::NonViolent,
		EMissionType::Witness, EMissionType::Exploration, EMissionType::Story};

	const EActorRole AllRoles[] = {EActorRole::Player, EActorRole::Ally, EActorRole::EnemyCombatant, EActorRole::EnemyVessel, EActorRole::MilitaryStructure,
		EActorRole::Civilian, EActorRole::PlaceOfWorship, EActorRole::SacredFigure, EActorRole::Neutral};

	const FHistoryPlace* Find(const char* Id)
	{
		for (const FHistoryPlace& Place : Places())
		{
			if (Place.Id == Id)
			{
				return &Place;
			}
		}
		return nullptr;
	}
}

DABDABA_TEST(HistoryDataset, Has128UniqueRows)
{
	DABDABA_CHECK_EQ(Places().size(), static_cast<std::size_t>(128));
	std::set<std::string> Ids;
	for (const FHistoryPlace& Place : Places())
	{
		Ids.insert(Place.Id);
	}
	DABDABA_CHECK_EQ(Ids.size(), static_cast<std::size_t>(128));
	DABDABA_CHECK(Find("H001") != nullptr);
	DABDABA_CHECK(Find("H128") != nullptr);
}

DABDABA_TEST(HistoryDataset, PlayabilityCountsMatchTheDesign)
{
	// docs/05 "The dataset, sheet and map": 65 / 41 / 15 / 4 / 3.
	int Counts[5] = {0, 0, 0, 0, 0};
	for (const FHistoryPlace& Place : Places())
	{
		++Counts[static_cast<int>(Place.Playability)];
	}
	DABDABA_CHECK_EQ(Counts[static_cast<int>(EPlayability::PlayableMission)], 65);
	DABDABA_CHECK_EQ(Counts[static_cast<int>(EPlayability::VisitAndLore)], 41);
	DABDABA_CHECK_EQ(Counts[static_cast<int>(EPlayability::ExplorationMission)], 15);
	DABDABA_CHECK_EQ(Counts[static_cast<int>(EPlayability::LoreOnly)], 4);
	DABDABA_CHECK_EQ(Counts[static_cast<int>(EPlayability::WitnessMission)], 3);
}

DABDABA_TEST(HistoryDataset, EveryRowFollowsItsPlayability)
{
	for (const FHistoryPlace& Place : Places())
	{
		const FPlaceAllowance Allowance = AllowanceFor(Place);
		// Every row keeps its plaque and lore, whatever else is allowed.
		DABDABA_CHECK(Allowance.bLoreAndPlaque);

		if (Place.Sensitivity == ESensitivity::High)
		{
			// Hard stop: no gameplay beyond the data row.
			DABDABA_CHECK(!Allowance.bMissionAllowed);
			DABDABA_CHECK(!Allowance.bPlayerViolence);
			DABDABA_CHECK(Allowance.bNeedsLegalAndCommunityReview);
			continue;
		}

		switch (Place.Playability)
		{
		case EPlayability::PlayableMission:
			// Either side, armies only, violence allowed.
			DABDABA_CHECK(Allowance.bMissionAllowed);
			DABDABA_CHECK(Allowance.bPlayerViolence);
			DABDABA_CHECK(Allowance.bEitherSide);
			DABDABA_CHECK(!Allowance.bWitnessOnly);
			break;
		case EPlayability::WitnessMission:
			// No player violence at all.
			DABDABA_CHECK(Allowance.bMissionAllowed);
			DABDABA_CHECK(Allowance.bWitnessOnly);
			DABDABA_CHECK(!Allowance.bPlayerViolence);
			DABDABA_CHECK(!Allowance.bEitherSide);
			break;
		case EPlayability::ExplorationMission:
			// No combat.
			DABDABA_CHECK(Allowance.bMissionAllowed);
			DABDABA_CHECK(!Allowance.bPlayerViolence);
			break;
		case EPlayability::LoreOnly:
		case EPlayability::VisitAndLore:
			// No mission.
			DABDABA_CHECK(!Allowance.bMissionAllowed);
			DABDABA_CHECK(!Allowance.bPlayerViolence);
			break;
		}

		DABDABA_CHECK_EQ(Allowance.bNeedsLegalAndCommunityReview, Place.Sensitivity == ESensitivity::Medium);
		DABDABA_CHECK_EQ(Allowance.bNeedsLocationCheck, !Place.bLocationExact);
	}
}

DABDABA_TEST(HistoryDataset, MissionTypesAgreeWithAllowanceForEveryRow)
{
	for (const FHistoryPlace& Place : Places())
	{
		const FPlaceAllowance Allowance = AllowanceFor(Place);
		for (const EMissionType Type : AllTypes)
		{
			const bool bTypeAllowed = Allowance.bMissionAllowed && MissionTypeAllowedForPlayability(Type, Place.Playability);
			if (bTypeAllowed && MissionTypeAllowsPlayerViolence(Type))
			{
				// Violent mission types only ever where the row allows violence.
				DABDABA_CHECK(Allowance.bPlayerViolence);
			}
			if (Place.Playability == EPlayability::WitnessMission && bTypeAllowed)
			{
				DABDABA_CHECK(Type == EMissionType::Witness);
			}
			if (Place.Playability == EPlayability::ExplorationMission && bTypeAllowed)
			{
				DABDABA_CHECK(!MissionTypeAllowsPlayerViolence(Type));
			}
		}
	}
}

DABDABA_TEST(HistoryDataset, ProtectedRolesNeverTakeDamageAtAnyRow)
{
	// Places of worship, civilians and sacred figures are never damaged, in any era, for any row and any mission type.
	for (const FHistoryPlace& Place : Places())
	{
		const FPlaceAllowance Allowance = AllowanceFor(Place);
		for (const EMissionType Type : AllTypes)
		{
			if (!(Allowance.bMissionAllowed && MissionTypeAllowedForPlayability(Type, Place.Playability)))
			{
				continue;
			}
			for (const EActorRole Instigator : AllRoles)
			{
				DABDABA_CHECK(!CanDamage(Type, Instigator, EActorRole::PlaceOfWorship));
				DABDABA_CHECK(!CanDamage(Type, Instigator, EActorRole::Civilian));
				DABDABA_CHECK(!CanDamage(Type, Instigator, EActorRole::SacredFigure));
				// Sacred figures never fight.
				DABDABA_CHECK(!CanDamage(Type, EActorRole::SacredFigure, Instigator));
				// No friendly fire.
				DABDABA_CHECK(!CanDamage(Type, EActorRole::Player, EActorRole::Player));
				DABDABA_CHECK(!CanDamage(Type, EActorRole::Player, EActorRole::Ally));
			}
			if (!Allowance.bPlayerViolence)
			{
				DABDABA_CHECK(!CanDamage(Type, EActorRole::Player, EActorRole::EnemyCombatant));
			}
		}
	}
}

DABDABA_TEST(HistoryDataset, HighSensitivityRowsAreHardStops)
{
	// Rows rated High whose playability names a mission: building them needs the founder (CLAUDE.md "Hard stops").
	std::set<std::string> HardStops;
	int HighRows = 0;
	for (const FHistoryPlace& Place : Places())
	{
		HighRows += Place.Sensitivity == ESensitivity::High ? 1 : 0;
		if (AllowanceFor(Place).bHardStop)
		{
			HardStops.insert(Place.Id);
		}
	}
	DABDABA_CHECK_EQ(HighRows, 16);
	const std::set<std::string> Expected = {"H026", "H045", "H059", "H080", "H095", "H104", "H114"};
	DABDABA_CHECK(HardStops == Expected);
}

DABDABA_TEST(HistoryDataset, SacredSitesAndLoreRowsHaveNoMission)
{
	// Sacred sites (Bodh Gaya, Sarnath, Golden Temple, Tawang), Kurukshetra, Somnath, Chamkaur (the Guru is never shown),
	// Chauri Chaura and Direct Action Day: lore and visits only.
	for (const char* Id : {"H006", "H009", "H010", "H014", "H039", "H065", "H077", "H079", "H116", "H127"})
	{
		const FHistoryPlace* Place = Find(Id);
		DABDABA_CHECK(Place != nullptr);
		if (Place)
		{
			DABDABA_CHECK(!AllowanceFor(*Place).bMissionAllowed);
		}
	}
}

DABDABA_TEST(HistoryDataset, FlagshipPlacesAreNotHigh)
{
	// docs/05's twelve flagships and Quit India: none is High, so all may be built; Medium ones need review.
	for (const char* Id : {"H012", "H037", "H040", "H041", "H052", "H061", "H075", "H072", "H074", "H085", "H090", "H107", "H120", "H122", "H123", "H125"})
	{
		const FHistoryPlace* Place = Find(Id);
		DABDABA_CHECK(Place != nullptr);
		if (Place)
		{
			DABDABA_CHECK(Place->Sensitivity != ESensitivity::High);
			DABDABA_CHECK(AllowanceFor(*Place).bMissionAllowed);
			DABDABA_CHECK(Place->Playability == EPlayability::PlayableMission);
		}
	}
}
