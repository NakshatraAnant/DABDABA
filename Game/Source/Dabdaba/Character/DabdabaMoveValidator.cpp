// Copyright Dabdaba project. All rights reserved.

#include "Character/DabdabaMoveValidator.h"

FDabdabaMoveValidator::EVerdict FDabdabaMoveValidator::CheckMove(const FVector& ClaimedLocation, const FVector& ServerLocation, double ClientTimeStamp, float MaxSpeed, const FLimits& Limits)
{
	const double Deviation = FVector::Dist(ClaimedLocation, ServerLocation);
	const double PreviousStamp = LastTimeStamp;
	const FVector Previous = LastClaimed;
	const bool bComparable = bHasLast && ClientTimeStamp > PreviousStamp;
	LastClaimed = ClaimedLocation;
	LastTimeStamp = ClientTimeStamp;
	bHasLast = true;

	if (bComparable)
	{
		const double Elapsed = FMath::Min(ClientTimeStamp - PreviousStamp, 1.0);
		Score = FMath::Max(0.f, Score - Limits.DecayPerSecond * static_cast<float>(Elapsed));
	}
	if (Deviation <= AgreementDistance)
	{
		GraceMoves = 0;
		return EVerdict::Ok;
	}
	if (GraceMoves > 0)
	{
		--GraceMoves;
		return EVerdict::Ok;
	}
	if (Deviation > Limits.TeleportDistance)
	{
		Score += 2.f;
		++Violations;
		return EVerdict::Teleport;
	}
	if (bComparable)
	{
		const double Elapsed = ClientTimeStamp - PreviousStamp;
		const double Travelled = FVector::Dist2D(ClaimedLocation, Previous);
		// A floor of 2 cm keeps rounding of the sent position from counting on very short moves.
		if (Travelled > MaxSpeed * Limits.SpeedTolerance * Elapsed + 2.0)
		{
			Score += 1.f;
			++Violations;
			return EVerdict::TooFast;
		}
	}
	return EVerdict::Ok;
}

void FDabdabaMoveValidator::Reset()
{
	bHasLast = false;
	GraceMoves = MaxGraceMoves;
}
