// Copyright [Working title]. All rights reserved.
//
// Converts Unreal history types into the engine-free rules' types (BharatRules, Rules/History*.h), so the game runs the
// same code the native tests check over every dataset row and mission row.

#pragma once

#include "CoreMinimal.h"
#include "History/BharatHistoryTypes.h"
#include "Rules/HistoryMechanics.h"
#include "Rules/HistoryRules.h"

class AActor;
class UBharatHistoryMissionDefinition;

namespace BharatHistoryBridge
{
	BHARAT_API bool ToRulesPlace(const FBharatHistoryPlaceRow& Row, bharat::rules::history::FHistoryPlace& Out);
	BHARAT_API std::vector<bharat::rules::history::FHistoryPlace> ToRulesPlaces(const TArray<const FBharatHistoryPlaceRow*>& Rows);
	BHARAT_API bharat::rules::history::FMissionSpec ToRulesSpec(const UBharatHistoryMissionDefinition& Definition);

	BHARAT_API bharat::rules::history::EMissionType ToRules(EBharatHistoryMissionType Type);
	BHARAT_API bharat::rules::history::FRadioConfig ToRadioConfig(const FBharatHistoryMechanics& Mechanics);
	BHARAT_API bharat::rules::history::FDirectionFindingConfig ToDirectionFindingConfig(const FBharatHistoryMechanics& Mechanics);
	BHARAT_API bharat::rules::history::FStealthConfig ToStealthConfig(const FBharatHistoryMechanics& Mechanics);
	BHARAT_API bharat::rules::history::FScoringConfig ToScoringConfig(const FBharatHistoryMechanics& Mechanics);

	/**
	 * Role of an actor in a running mission, from its tags (BharatHistoryTags) and whether a player controls it.
	 * Untagged non-player actors are Neutral, so nothing untagged can ever be damaged by a player.
	 */
	BHARAT_API bharat::rules::history::EActorRole RoleOf(const AActor* Actor);

	/** Unreal units (cm) in the level's XY plane to metres for the mechanics rules. */
	inline bharat::rules::history::FVec2 ToMetres2D(const FVector& Location)
	{
		return {Location.X / 100.0, Location.Y / 100.0};
	}
}
