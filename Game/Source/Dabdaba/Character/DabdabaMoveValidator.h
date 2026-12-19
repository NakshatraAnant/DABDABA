// Copyright Dabdaba project. All rights reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * Judges the positions a client claims, independently of the engine's own correction. The engine already snaps a wrong
 * client back; this adds memory: repeated impossible moves build a score, and the game mode removes the player when the
 * score reaches the limit. One lag spike fades away again. Plain struct, so it is tested without a world.
 */
struct DABDABA_API FDabdabaMoveValidator
{
	static constexpr int32 MaxGraceMoves = 90;
	/** Claims this close to the server's own result are always fine, whatever path the client took, in cm. */
	static constexpr float AgreementDistance = 50.f;

	struct FLimits
	{
		float SpeedTolerance = 1.35f;
		float TeleportDistance = 500.f;
		float DecayPerSecond = 0.5f;
		float ScoreLimit = 20.f;
	};

	enum class EVerdict : uint8
	{
		Ok,
		TooFast,
		Teleport
	};

	/**
	 * One client move. ClaimedLocation is the client's end position, ServerLocation the server's simulation of the same
	 * move, MaxSpeed the horizontal speed allowed now. Vertical motion is ignored for speed (falls are the server's).
	 */
	EVerdict CheckMove(const FVector& ClaimedLocation, const FVector& ServerLocation, double ClientTimeStamp, float MaxSpeed, const FLimits& Limits);

	/**
	 * The server moved the character itself (spawn, hospital, leaving a vehicle). Moves still in flight claim the old
	 * place, so nothing is judged until the client has caught up once, or MaxGraceMoves moves have arrived.
	 */
	void Reset();

	bool IsOverLimit(const FLimits& Limits) const { return Score >= Limits.ScoreLimit; }
	float GetScore() const { return Score; }
	int32 GetViolationCount() const { return Violations; }

private:
	FVector LastClaimed = FVector::ZeroVector;
	double LastTimeStamp = 0.0;
	float Score = 0.f;
	int32 Violations = 0;
	int32 GraceMoves = MaxGraceMoves;
	bool bHasLast = false;
};
