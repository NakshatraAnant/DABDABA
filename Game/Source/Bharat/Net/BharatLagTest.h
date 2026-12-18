// Copyright Bharat project. All rights reserved.

#pragma once

#include "Character/BharatMoveValidator.h"
#include "CoreMinimal.h"

class UWorld;

/** Network conditions of a lag test. The project's acceptance case is 150 ms round trip with 1% loss. */
struct BHARAT_API FBharatLagProfile
{
	int32 OneWayLagMs = 75;
	int32 VarianceMs = 10;
	int32 LossPercent = 1;
};

/** Result of the headless movement simulation. */
struct BHARAT_API FBharatLagSimulationResult
{
	int32 MovesSent = 0;
	int32 MovesDelivered = 0;
	int32 Corrections = 0;
	int32 Violations = 0;
	/** Largest distance between client and server once every move has arrived, in cm. */
	double FinalErrorCm = 0.0;
	double LargestCorrectionCm = 0.0;
	bool bKicked = false;
};

namespace BharatLagTest
{
	/** Applies packet simulation to the world's net driver. False when the build or world has no driver for it. */
	BHARAT_API bool ApplyToWorld(UWorld* World, const FBharatLagProfile& Profile);

	/**
	 * Headless client and server walking the same path with delayed, reordered and lost moves, using the engine's scheme
	 * (moves are resent until acknowledged, corrections replay the unacknowledged ones) and the real validator and
	 * stamina step. SpeedCheat multiplies the client's own speed; 1 is an honest client.
	 */
	BHARAT_API FBharatLagSimulationResult SimulateMovement(const FBharatLagProfile& Profile, double Seconds, int32 Seed, double SpeedCheat = 1.0);
}
