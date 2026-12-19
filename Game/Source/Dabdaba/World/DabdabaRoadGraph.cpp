// Copyright DABDABA. All rights reserved.

#include "World/DabdabaRoadGraph.h"

#include "Algo/BinarySearch.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	constexpr double MetresToCm = 100.0;

	bool ReadPoint(const TSharedPtr<FJsonValue>& Value, FVector& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Coords = nullptr;
		if (!Value.IsValid() || !Value->TryGetArray(Coords) || Coords->Num() < 2)
		{
			return false;
		}
		Out.X = (*Coords)[0]->AsNumber() * MetresToCm;
		Out.Y = (*Coords)[1]->AsNumber() * MetresToCm;
		Out.Z = Coords->Num() > 2 ? (*Coords)[2]->AsNumber() * MetresToCm : 0.0;
		return true;
	}

	bool ReadPolyline(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, FDabdabaPolyline& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Points = nullptr;
		if (!Object->TryGetArrayField(Field, Points))
		{
			return false;
		}
		for (const TSharedPtr<FJsonValue>& PointValue : *Points)
		{
			FVector Point;
			if (!ReadPoint(PointValue, Point))
			{
				return false;
			}
			Out.Points.Add(Point);
		}
		Out.Build();
		return Out.Points.Num() >= 2;
	}

	FString GetStringOr(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, const FString& Default = FString())
	{
		FString Value;
		return Object->TryGetStringField(Field, Value) ? Value : Default;
	}

	double GetNumberOr(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, double Default)
	{
		double Value = Default;
		return Object->TryGetNumberField(Field, Value) ? Value : Default;
	}

	bool GetBoolOr(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, bool Default)
	{
		bool Value = Default;
		return Object->TryGetBoolField(Field, Value) ? Value : Default;
	}
}

void FDabdabaPolyline::Build()
{
	Cumulative.Reset(Points.Num());
	float Total = 0.f;
	for (int32 Index = 0; Index < Points.Num(); ++Index)
	{
		if (Index > 0)
		{
			Total += static_cast<float>(FVector::Dist(Points[Index - 1], Points[Index]));
		}
		Cumulative.Add(Total);
	}
}

void FDabdabaPolyline::Sample(float Distance, FVector& OutPosition, FVector& OutDirection) const
{
	if (Points.Num() == 0)
	{
		OutPosition = FVector::ZeroVector;
		OutDirection = FVector::ForwardVector;
		return;
	}
	if (Points.Num() == 1)
	{
		OutPosition = Points[0];
		OutDirection = FVector::ForwardVector;
		return;
	}
	const float D = FMath::Clamp(Distance, 0.f, Length());
	// Binary search for the segment containing D.
	int32 Upper = Algo::UpperBound(Cumulative, D);
	Upper = FMath::Clamp(Upper, 1, Points.Num() - 1);
	const int32 Lower = Upper - 1;
	const float Span = Cumulative[Upper] - Cumulative[Lower];
	const float Alpha = Span > KINDA_SMALL_NUMBER ? (D - Cumulative[Lower]) / Span : 0.f;
	OutPosition = FMath::Lerp(Points[Lower], Points[Upper], static_cast<double>(Alpha));
	OutDirection = (Points[Upper] - Points[Lower]).GetSafeNormal();
}

double FDabdabaPolyline::Closest(const FVector& Position, float& OutDistanceAlong, FVector& OutDirection) const
{
	double Best = TNumericLimits<double>::Max();
	OutDistanceAlong = 0.f;
	OutDirection = FVector::ForwardVector;
	for (int32 Index = 1; Index < Points.Num(); ++Index)
	{
		const FVector A(Points[Index - 1].X, Points[Index - 1].Y, 0.0);
		const FVector B(Points[Index].X, Points[Index].Y, 0.0);
		const FVector P(Position.X, Position.Y, 0.0);
		const FVector Closest = FMath::ClosestPointOnSegment(P, A, B);
		const double DistSq = FVector::DistSquared(P, Closest);
		if (DistSq < Best)
		{
			Best = DistSq;
			OutDistanceAlong = Cumulative[Index - 1] + static_cast<float>(FVector::Dist(A, Closest));
			OutDirection = (B - A).GetSafeNormal();
		}
	}
	return Best;
}

bool FDabdabaNoParkingArea::Contains(const FVector& Position) const
{
	// Even-odd ray casting in the ground plane.
	bool bInside = false;
	const int32 Count = Polygon.Num();
	for (int32 I = 0, J = Count - 1; I < Count; J = I++)
	{
		const FVector2D& A = Polygon[I];
		const FVector2D& B = Polygon[J];
		if (((A.Y > Position.Y) != (B.Y > Position.Y)) && (Position.X < (B.X - A.X) * (Position.Y - A.Y) / (B.Y - A.Y) + A.X))
		{
			bInside = !bInside;
		}
	}
	return bInside;
}

bool FDabdabaRoadGraphJson::ParseTile(const FString& JsonText, FDabdabaRoadTile& OutTile, FString& OutError)
{
	OutTile = FDabdabaRoadTile();
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonText);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		OutError = TEXT("not valid JSON");
		return false;
	}
	const FString Schema = GetStringOr(Root, TEXT("schema"));
	if (Schema != SchemaId)
	{
		OutError = FString::Printf(TEXT("unexpected schema '%s' (want %s)"), *Schema, SchemaId);
		return false;
	}
	const TSharedPtr<FJsonObject>* TileObject = nullptr;
	if (Root->TryGetObjectField(TEXT("tile"), TileObject))
	{
		OutTile.Coord.X = static_cast<int32>(GetNumberOr(*TileObject, TEXT("x"), 0.0));
		OutTile.Coord.Y = static_cast<int32>(GetNumberOr(*TileObject, TEXT("y"), 0.0));
	}

	// Signals first, so lanes can resolve their signal index.
	TMap<FString, int32> SignalIndexById;
	const TArray<TSharedPtr<FJsonValue>>* Signals = nullptr;
	if (Root->TryGetArrayField(TEXT("signals"), Signals))
	{
		for (const TSharedPtr<FJsonValue>& Value : *Signals)
		{
			const TSharedPtr<FJsonObject> Object = Value->AsObject();
			if (!Object.IsValid())
			{
				continue;
			}
			FDabdabaRoadSignal Signal;
			Signal.Id = GetStringOr(Object, TEXT("id"));
			Signal.JunctionId = GetStringOr(Object, TEXT("junction_id"), Signal.Id);
			Signal.Plan = FName(*GetStringOr(Object, TEXT("plan"), TEXT("two_phase")));
			Signal.OffsetSeconds = Object->HasField(TEXT("offset_s")) ? static_cast<int32>(GetNumberOr(Object, TEXT("offset_s"), 0.0)) : INDEX_NONE;
			const TSharedPtr<FJsonValue> PositionValue = Object->TryGetField(TEXT("position"));
			ReadPoint(PositionValue, Signal.Position);
			if (Signal.Id.IsEmpty())
			{
				OutError = TEXT("signal without id");
				return false;
			}
			SignalIndexById.Add(Signal.Id, OutTile.Signals.Add(MoveTemp(Signal)));
		}
	}

	TMap<FString, int32> LaneIndexById;
	TArray<TArray<FString>> NextIds;
	const TArray<TSharedPtr<FJsonValue>>* Lanes = nullptr;
	if (Root->TryGetArrayField(TEXT("lanes"), Lanes))
	{
		for (const TSharedPtr<FJsonValue>& Value : *Lanes)
		{
			const TSharedPtr<FJsonObject> Object = Value->AsObject();
			if (!Object.IsValid())
			{
				continue;
			}
			FDabdabaRoadLane Lane;
			Lane.Id = GetStringOr(Object, TEXT("id"));
			if (Lane.Id.IsEmpty() || !ReadPolyline(Object, TEXT("points"), Lane.Line))
			{
				OutError = FString::Printf(TEXT("lane '%s' needs an id and at least two points"), *Lane.Id);
				return false;
			}
			Lane.SpeedLimitKmh = static_cast<float>(GetNumberOr(Object, TEXT("speed_limit_kmh"), 0.0));
			Lane.bOneWay = GetBoolOr(Object, TEXT("one_way"), false);
			Lane.WidthM = static_cast<float>(GetNumberOr(Object, TEXT("width_m"), 3.2));
			Lane.Surface = FName(*GetStringOr(Object, TEXT("surface"), TEXT("tar")));
			Lane.bLowLying = GetBoolOr(Object, TEXT("low_lying"), false);
			const FString SignalId = GetStringOr(Object, TEXT("signal_id"));
			if (!SignalId.IsEmpty())
			{
				const int32* SignalIndex = SignalIndexById.Find(SignalId);
				if (!SignalIndex)
				{
					OutError = FString::Printf(TEXT("lane '%s' names unknown signal '%s'"), *Lane.Id, *SignalId);
					return false;
				}
				Lane.SignalIndex = *SignalIndex;
				Lane.SignalGroup = static_cast<int32>(GetNumberOr(Object, TEXT("signal_group"), 0.0));
				// The stop line sits stop_line_back_m before the lane end (default 2 m), where the junction starts.
				const float Back = static_cast<float>(GetNumberOr(Object, TEXT("stop_line_back_m"), 2.0) * MetresToCm);
				Lane.StopLineDistance = FMath::Max(Lane.Line.Length() - Back, 0.f);
			}
			TArray<FString> LaneNext;
			const TArray<TSharedPtr<FJsonValue>>* NextValues = nullptr;
			if (Object->TryGetArrayField(TEXT("next"), NextValues))
			{
				for (const TSharedPtr<FJsonValue>& NextValue : *NextValues)
				{
					LaneNext.Add(NextValue->AsString());
				}
			}
			OutTile.TotalLaneLengthCm += Lane.Line.Length();
			LaneIndexById.Add(Lane.Id, OutTile.Lanes.Num());
			NextIds.Add(MoveTemp(LaneNext));
			OutTile.Lanes.Add(MoveTemp(Lane));
		}
	}
	for (int32 LaneIndex = 0; LaneIndex < OutTile.Lanes.Num(); ++LaneIndex)
	{
		for (const FString& NextId : NextIds[LaneIndex])
		{
			// Lanes continuing into another tile are not listed here; the traffic sim hands agents over by position.
			if (const int32* NextIndex = LaneIndexById.Find(NextId))
			{
				OutTile.Lanes[LaneIndex].Next.Add(*NextIndex);
			}
		}
		FDabdabaRoadLane& Lane = OutTile.Lanes[LaneIndex];
		if (Lane.SignalIndex != INDEX_NONE)
		{
			FDabdabaStopLine Stop;
			Stop.LaneIndex = LaneIndex;
			Stop.Group = Lane.SignalGroup;
			Stop.DistanceAlongLane = Lane.StopLineDistance;
			FVector Direction;
			Lane.Line.Sample(Lane.StopLineDistance, Stop.Position, Direction);
			OutTile.Signals[Lane.SignalIndex].StopLines.Add(Stop);
		}
	}

	const TArray<TSharedPtr<FJsonValue>>* Footpaths = nullptr;
	if (Root->TryGetArrayField(TEXT("footpaths"), Footpaths))
	{
		for (const TSharedPtr<FJsonValue>& Value : *Footpaths)
		{
			const TSharedPtr<FJsonObject> Object = Value->AsObject();
			if (!Object.IsValid())
			{
				continue;
			}
			FDabdabaFootpath Path;
			Path.Id = GetStringOr(Object, TEXT("id"));
			if (!ReadPolyline(Object, TEXT("points"), Path.Line))
			{
				OutError = FString::Printf(TEXT("footpath '%s' needs at least two points"), *Path.Id);
				return false;
			}
			Path.WidthM = static_cast<float>(GetNumberOr(Object, TEXT("width_m"), 2.0));
			Path.bCrossing = GetBoolOr(Object, TEXT("crossing"), false);
			const FString SignalId = GetStringOr(Object, TEXT("signal_id"));
			if (const int32* SignalIndex = SignalId.IsEmpty() ? nullptr : SignalIndexById.Find(SignalId))
			{
				Path.CrossingSignalIndex = *SignalIndex;
			}
			OutTile.TotalFootpathLengthCm += Path.Line.Length();
			OutTile.Footpaths.Add(MoveTemp(Path));
		}
	}

	const TArray<TSharedPtr<FJsonValue>>* NoParking = nullptr;
	if (Root->TryGetArrayField(TEXT("no_parking"), NoParking))
	{
		for (const TSharedPtr<FJsonValue>& Value : *NoParking)
		{
			const TSharedPtr<FJsonObject> Object = Value->AsObject();
			const TArray<TSharedPtr<FJsonValue>>* Points = nullptr;
			if (!Object.IsValid() || !Object->TryGetArrayField(TEXT("polygon"), Points) || Points->Num() < 3)
			{
				OutError = TEXT("no_parking area needs a polygon of at least three points");
				return false;
			}
			FDabdabaNoParkingArea Area;
			Area.Id = GetStringOr(Object, TEXT("id"));
			for (const TSharedPtr<FJsonValue>& PointValue : *Points)
			{
				FVector Point;
				if (!ReadPoint(PointValue, Point))
				{
					OutError = TEXT("bad no_parking point");
					return false;
				}
				Area.Polygon.Add(FVector2D(Point.X, Point.Y));
			}
			OutTile.NoParking.Add(MoveTemp(Area));
		}
	}
	return true;
}

FString FDabdabaRoadGraphFileLoader::TileFileName(const FIntPoint& Coord)
{
	return FString::Printf(TEXT("tile_%d_%d.json"), Coord.X, Coord.Y);
}

bool FDabdabaRoadGraphFileLoader::LoadTile(const FIntPoint& Coord, FDabdabaRoadTile& OutTile, FString& OutError)
{
	OutError.Reset();
	const FString Path = FPaths::Combine(Directory, TileFileName(Coord));
	if (!IFileManager::Get().FileExists(*Path))
	{
		return false;
	}
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		OutError = FString::Printf(TEXT("cannot read %s"), *Path);
		return false;
	}
	if (!FDabdabaRoadGraphJson::ParseTile(Text, OutTile, OutError))
	{
		OutError = FString::Printf(TEXT("%s: %s"), *Path, *OutError);
		return false;
	}
	OutTile.Coord = Coord;
	return true;
}

bool FDabdabaRoadGraphMemoryLoader::LoadTile(const FIntPoint& Coord, FDabdabaRoadTile& OutTile, FString& OutError)
{
	OutError.Reset();
	const FString* Text = TilesJson.Find(Coord);
	if (!Text)
	{
		return false;
	}
	if (!FDabdabaRoadGraphJson::ParseTile(*Text, OutTile, OutError))
	{
		return false;
	}
	OutTile.Coord = Coord;
	return true;
}
