// Copyright [Working title]. All rights reserved.

#pragma once

#include "Engine/EngineTypes.h"

/** Custom collision channels. Must match [/Script/Engine.CollisionProfile] in Config/DefaultEngine.ini. */
namespace BharatCollision
{
	/** Server-side ballistics traces (Combat). Blocks on anything solid; materials decide penetration. */
	inline constexpr ECollisionChannel Bullet = ECC_GameTraceChannel1;
	/** Context-button traces (Enter, Talk, Buy, Arrest). Only interactables block it. */
	inline constexpr ECollisionChannel Interaction = ECC_GameTraceChannel2;
	/** Witness and camera line-of-sight checks (Law evidence, police AI). */
	inline constexpr ECollisionChannel LineOfSight = ECC_GameTraceChannel3;
	/** Object type of zone, safe-zone and job-area volumes. */
	inline constexpr ECollisionChannel Zone = ECC_GameTraceChannel4;

	inline const FName ZoneVolumeProfile(TEXT("BharatZoneVolume"));
	inline const FName InteractableProfile(TEXT("BharatInteractable"));
}
