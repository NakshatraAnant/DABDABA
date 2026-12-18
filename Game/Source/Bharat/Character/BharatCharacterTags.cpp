// Copyright [Working title]. All rights reserved.

#include "Character/BharatCharacterTags.h"

namespace BharatTags
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Injury_Bleeding, "Bharat.Injury.Bleeding", "At least one open wound is bleeding.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Injury_Fracture_Arm, "Bharat.Injury.Fracture.Arm", "Broken arm: no aiming.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Injury_Fracture_Leg, "Bharat.Injury.Fracture.Leg", "Broken leg: limp, no running, no two-wheelers.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Injury_Head, "Bharat.Injury.Head", "Head injury: blurred vision.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Downed, "Bharat.State.Downed", "Collapsed, waiting for a medic or the hospital.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Sleeping, "Bharat.State.Sleeping", "Asleep at home or in a rented room.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Damage, "Bharat.Data.Damage", "SetByCaller: health damage of one hit.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_HealthPerPeriod, "Bharat.Data.HealthPerPeriod", "SetByCaller: health lost per bleeding period.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_BloodPerPeriod, "Bharat.Data.BloodPerPeriod", "SetByCaller: blood volume lost per bleeding period.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Health, "Bharat.Data.Health", "SetByCaller: health after treatment.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Blood, "Bharat.Data.Blood", "SetByCaller: blood volume after treatment.");
}
