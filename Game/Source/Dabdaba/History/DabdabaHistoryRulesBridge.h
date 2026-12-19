// Copyright DABDABA. All rights reserved.
//
// Converts Unreal history types into the engine-free rules' types (DabdabaRules, Rules/History*.h), so the game runs the
// same code the native tests check over every dataset row and mission row.

#pragma once

#include "CoreMinimal.h"
#include "History/DabdabaHistoryTypes.h"
#include "Rules/HistoryMechanics.h"
#include "Rules/HistoryRules.h"

class AActor;
class UDabdabaHistoryMissionDefinition;

namespace DabdabaHistoryBridge
{
	DABDABA_API bool ToRulesPlace(const FDabdabaHistoryPlaceRow& Row, dabdaba::rules::history::FHistoryPlace& Out);
	DABDABA_API std::vector<dabdaba::rules::history::FHistoryPlace> ToRulesPlaces(const TArray<const FDabdabaHistoryPlaceRow*>& Rows);
	DABDABA_API dabdaba::rules::history::FMissionSpec ToRulesSpec(const UDabdabaHistoryMissionDefinition& Definition);

	DABDABA_API dabdaba::rules::history::EMissionType ToRules(EDabdabaHistoryMissionType Type);
	DABDABA_API dabdaba::rules::history::FRadioConfig ToRadioConfig(const FDabdabaHistoryMechanics& Mechanics);
	DABDABA_API dabdaba::rules::history::FDirectionFindingConfig ToDirectionFindingConfig(const FDabdabaHistoryMechanics& Mechanics);
	DABDABA_API dabdaba::rules::history::FStealthConfig ToStealthConfig(const FDabdabaHistoryMechanics& Mechanics);
	DABDABA_API dabdaba::rules::history::FScoringConfig ToScoringConfig(const FDabdabaHistoryMechanics& Mechanics);

	/**
	 * Role of an actor in a running mission, from its tags (DabdabaHistoryTags) and whether a player controls it.
	 * Untagged non-player actors are Neutral, so nothing untagged can ever be damaged by a player.
	 */
	DABDABA_API dabdaba::rules::history::EActorRole RoleOf(const AActor* Actor);

	/** Unreal units (cm) in the level's XY plane to metres for the mechanics rules. */
	inline dabdaba::rules::history::FVec2 ToMetres2D(const FVector& Location)
	{
		return {Location.X / 100.0, Location.Y / 100.0};
	}
}
