// Copyright [Working title]. All rights reserved.

#include "BharatPrismBrushBuilder.h"

#include "Engine/Brush.h"

double UBharatPrismBrushBuilder::SignedArea2(const TArray<FVector2D>& Points)
{
	double Sum = 0.0;
	for (int32 i = 0; i < Points.Num(); ++i)
	{
		const FVector2D& A = Points[i];
		const FVector2D& B = Points[(i + 1) % Points.Num()];
		Sum += A.X * B.Y - B.X * A.Y;
	}
	return Sum;
}

bool UBharatPrismBrushBuilder::Build(UWorld* InWorld, ABrush* InBrush)
{
	const int32 N = Polygon.Num();
	if (N < 3 || Triangles.Num() < 3 || Triangles.Num() % 3 != 0 || ZMax <= ZMin)
	{
		return BadParameters(NSLOCTEXT("BharatEditor", "PrismBadParams", "Prism needs a polygon, its triangles and ZMax > ZMin"));
	}
	for (const int32 Index : Triangles)
	{
		if (Index < 0 || Index >= N)
		{
			return BadParameters(NSLOCTEXT("BharatEditor", "PrismBadIndex", "Prism triangle index out of range"));
		}
	}

	BeginBrush(false, TEXT("BharatPrism"));
	// Vertex i is the bottom ring, N + i the top ring.
	for (const FVector2D& P : Polygon)
	{
		Vertex3f(P.X, P.Y, ZMin);
	}
	for (const FVector2D& P : Polygon)
	{
		Vertex3f(P.X, P.Y, ZMax);
	}

	auto Corner = [this, N](int32 Index)
	{
		const FVector2D& P = Polygon[Index % N];
		return FVector(P.X, P.Y, Index < N ? ZMin : ZMax);
	};
	auto AddTriangle = [this, &Corner](int32 A, int32 B, int32 C, const FVector& Outward)
	{
		const FVector Normal = FVector::CrossProduct(Corner(B) - Corner(A), Corner(C) - Corner(B));
		if (FVector::DotProduct(Normal, Outward) < 0.0)
		{
			Swap(B, C);
		}
		Poly3i(+1, A, B, C, TEXT("BharatPrism"));
	};

	for (int32 t = 0; t < Triangles.Num(); t += 3)
	{
		const int32 A = Triangles[t], B = Triangles[t + 1], C = Triangles[t + 2];
		AddTriangle(A, B, C, FVector(0, 0, -1));
		AddTriangle(N + A, N + B, N + C, FVector(0, 0, 1));
	}

	const double Orientation = SignedArea2(Polygon) >= 0.0 ? 1.0 : -1.0;
	for (int32 i = 0; i < N; ++i)
	{
		const int32 j = (i + 1) % N;
		const FVector2D Edge = Polygon[j] - Polygon[i];
		// For a counter-clockwise polygon the outside of edge (dx, dy) is (dy, -dx).
		const FVector Outward(Edge.Y * Orientation, -Edge.X * Orientation, 0.0);
		AddTriangle(i, j, N + j, Outward);
		AddTriangle(i, N + j, N + i, Outward);
	}
	return EndBrush(InWorld, InBrush);
}
