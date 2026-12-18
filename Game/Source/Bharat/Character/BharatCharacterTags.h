// Copyright [Working title]. All rights reserved.
//
// Native gameplay tags of the body (no ini entry needed). Other systems read them on the character's ability system:
// Combat refuses aiming with Injury.Fracture.Arm, Vehicles refuse two-wheelers with Injury.Fracture.Leg, the HUD blurs
// with Injury.Head, and everyone treats State.Downed as "cannot act".

#pragma once

#include "NativeGameplayTags.h"

namespace BharatTags
{
	BHARAT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Injury_Bleeding);
	BHARAT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Injury_Fracture_Arm);
	BHARAT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Injury_Fracture_Leg);
	BHARAT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Injury_Head);
	BHARAT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Downed);
	BHARAT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Sleeping);

	/** SetByCaller magnitudes of the C++ gameplay effects. */
	BHARAT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Damage);
	BHARAT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_HealthPerPeriod);
	BHARAT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_BloodPerPeriod);
	BHARAT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Health);
	BHARAT_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Blood);
}
