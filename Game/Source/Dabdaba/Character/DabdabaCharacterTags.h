// Copyright DABDABA. All rights reserved.
//
// Native gameplay tags of the body (no ini entry needed). Other systems read them on the character's ability system:
// Combat refuses aiming with Injury.Fracture.Arm, Vehicles refuse two-wheelers with Injury.Fracture.Leg, the HUD blurs
// with Injury.Head, and everyone treats State.Downed as "cannot act".

#pragma once

#include "NativeGameplayTags.h"

namespace DabdabaTags
{
	DABDABA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Injury_Bleeding);
	DABDABA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Injury_Fracture_Arm);
	DABDABA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Injury_Fracture_Leg);
	DABDABA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Injury_Head);
	DABDABA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Downed);
	DABDABA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Sleeping);

	/** SetByCaller magnitudes of the C++ gameplay effects. */
	DABDABA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Damage);
	DABDABA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_HealthPerPeriod);
	DABDABA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_BloodPerPeriod);
	DABDABA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Health);
	DABDABA_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Blood);
}
