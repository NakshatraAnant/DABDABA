// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Builders/EditorBrushBuilder.h"

#include "BharatPrismBrushBuilder.generated.h"

/**
 * Brush builder for a vertical prism over a simple (possibly non-convex) polygon, used for zone volumes.
 * Coordinates are relative to the volume actor. Faces are wound so the right-handed (P1 - P0) x (P2 - P1) points out,
 * the same convention UCubeBuilder uses for a solid brush.
 */
UCLASS(Transient)
class UBharatPrismBrushBuilder : public UEditorBrushBuilder
{
	GENERATED_BODY()

public:
	TArray<FVector2D> Polygon;
	TArray<int32> Triangles;
	float ZMin = 0.f;
	float ZMax = 100.f;

	virtual bool Build(UWorld* InWorld, ABrush* InBrush = nullptr) override;

	/** Twice the signed area of a polygon in the XY plane (positive when counter-clockwise in a right-handed XY frame). */
	static double SignedArea2(const TArray<FVector2D>& Points);
};
