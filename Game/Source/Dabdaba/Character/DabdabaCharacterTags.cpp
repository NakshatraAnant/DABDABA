// Copyright DABDABA. All rights reserved.

#include "Character/DabdabaCharacterTags.h"

namespace DabdabaTags
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Injury_Bleeding, "Dabdaba.Injury.Bleeding", "At least one open wound is bleeding.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Injury_Fracture_Arm, "Dabdaba.Injury.Fracture.Arm", "Broken arm: no aiming.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Injury_Fracture_Leg, "Dabdaba.Injury.Fracture.Leg", "Broken leg: limp, no running, no two-wheelers.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Injury_Head, "Dabdaba.Injury.Head", "Head injury: blurred vision.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Downed, "Dabdaba.State.Downed", "Collapsed, waiting for a medic or the hospital.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Sleeping, "Dabdaba.State.Sleeping", "Asleep at home or in a rented room.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Damage, "Dabdaba.Data.Damage", "SetByCaller: health damage of one hit.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_HealthPerPeriod, "Dabdaba.Data.HealthPerPeriod", "SetByCaller: health lost per bleeding period.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_BloodPerPeriod, "Dabdaba.Data.BloodPerPeriod", "SetByCaller: blood volume lost per bleeding period.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Health, "Dabdaba.Data.Health", "SetByCaller: health after treatment.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Data_Blood, "Dabdaba.Data.Blood", "SetByCaller: blood volume after treatment.");
}
