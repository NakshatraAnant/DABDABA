// See BharatMapSubsystem.h.

#include "UI/BharatMapSubsystem.h"

#include "Algo/Reverse.h"
#include "Core/BharatContentSubsystem.h"
#include "Economy/BharatEconomyTypes.h"
#include "Economy/BharatShopActor.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/PlatformTime.h"
#include "History/BharatHeritageSite.h"
#include "History/BharatHistorySubsystem.h"
#include "Jobs/BharatJobPoint.h"
#include "Kismet/GameplayStatics.h"
#include "Law/BharatSafeZoneVolume.h"
#include "UI/BharatText.h"
#include "World/BharatRoadGraph.h"
#include "World/BharatRoadGraphSubsystem.h"
#include "World/BharatZoneSubsystem.h"

namespace
{
	constexpr int32 TilesPerUpdate = 2;
	constexpr int32 MaxMapTiles = 256;
	constexpr int32 AreaGrid = 15;
	constexpr double AreaStepCm = 15000.0;
	/** Lane ends closer than this are one junction. */
	constexpr float JoinCm = 400.f;
	constexpr float RerouteCm = 6000.f;
	/** Level designers tag the police station actor with this (docs/manual/WS-G.md). */
	const FName PoliceStationTag(TEXT("Bharat.PoliceStation"));

	float DistanceToSegment(const FVector2f& P, const FVector2f& A, const FVector2f& B, FVector2f& OutClosest)
	{
		const FVector2f AB = B - A;
		const float Length = AB.SizeSquared();
		const float T = Length > UE_SMALL_NUMBER ? FMath::Clamp(FVector2f::DotProduct(P - A, AB) / Length, 0.f, 1.f) : 0.f;
		OutClosest = A + AB * T;
		return FVector2f::Distance(P, OutClosest);
	}
}

bool UBharatMapSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return !IsRunningDedicatedServer() && World && World->IsGameWorld() && Super::ShouldCreateSubsystem(Outer);
}

EBharatShape UBharatMapSubsystem::ShapeFor(EBharatMapMarker Kind)
{
	switch (Kind)
	{
	case EBharatMapMarker::Job: return EBharatShape::Circle;
	case EBharatMapMarker::Shop: return EBharatShape::Square;
	case EBharatMapMarker::Police: return EBharatShape::Shield;
	case EBharatMapMarker::GangTurf: return EBharatShape::Triangle;
	case EBharatMapMarker::SafeZone: return EBharatShape::SafeRing;
	case EBharatMapMarker::Heritage: return EBharatShape::Diamond;
	}
	return EBharatShape::Circle;
}

EBharatUIColour UBharatMapSubsystem::ColourFor(EBharatMapMarker Kind)
{
	switch (Kind)
	{
	case EBharatMapMarker::Job: return EBharatUIColour::Teal;
	case EBharatMapMarker::Shop: return EBharatUIColour::Saffron;
	case EBharatMapMarker::Police: return EBharatUIColour::PoliceBlue;
	case EBharatMapMarker::GangTurf: return EBharatUIColour::Siren;
	case EBharatMapMarker::SafeZone: return EBharatUIColour::Paper;
	case EBharatMapMarker::Heritage: return EBharatUIColour::Gold;
	}
	return EBharatUIColour::Paper;
}

const TCHAR* UBharatMapSubsystem::LabelKeyFor(EBharatMapMarker Kind)
{
	switch (Kind)
	{
	case EBharatMapMarker::Job: return TEXT("Map.Legend.Jobs");
	case EBharatMapMarker::Shop: return TEXT("Map.Legend.Shops");
	case EBharatMapMarker::Police: return TEXT("Map.Legend.Police");
	case EBharatMapMarker::GangTurf: return TEXT("Map.Legend.Turf");
	case EBharatMapMarker::SafeZone: return TEXT("Map.Legend.Safe");
	case EBharatMapMarker::Heritage: return TEXT("Map.Legend.Heritage");
	}
	return TEXT("Map.Legend.Jobs");
}

void UBharatMapSubsystem::LoadTile(const FIntPoint& Coord)
{
	FTileRoads& Out = Tiles.Add(Coord);
	UBharatRoadGraphSubsystem* Graph = GetWorld()->GetSubsystem<UBharatRoadGraphSubsystem>();
	if (!Graph)
	{
		return;
	}
	for (const FBharatRoadLane& Lane : Graph->GetTile(Coord).Lanes)
	{
		FBharatMapRoad Road;
		Road.WidthM = Lane.WidthM;
		Road.bOneWay = Lane.bOneWay;
		for (const FVector& Point : Lane.Line.Points)
		{
			Road.Points.Add(FVector2f(static_cast<float>(Point.X), static_cast<float>(Point.Y)));
		}
		if (Road.Points.Num() > 1)
		{
			Out.Roads.Add(MoveTemp(Road));
		}
	}
}

void UBharatMapSubsystem::Update(const FVector2D& CentreCm, float RadiusCm)
{
	const UBharatRoadGraphSubsystem* Graph = GetWorld()->GetSubsystem<UBharatRoadGraphSubsystem>();
	if (Graph)
	{
		const FIntPoint Middle = Graph->TileAt(FVector(CentreCm, 0.0));
		const int32 Reach = FMath::Clamp(FMath::CeilToInt(RadiusCm / FMath::Max(1.f, Graph->GetTileSizeCm())), 1, 7);
		int32 Loaded = 0;
		// Rings outwards, so the nearest streets appear first.
		for (int32 Ring = 0; Ring <= Reach && Loaded < TilesPerUpdate; ++Ring)
		{
			for (int32 Y = -Ring; Y <= Ring && Loaded < TilesPerUpdate; ++Y)
			{
				for (int32 X = -Ring; X <= Ring && Loaded < TilesPerUpdate; ++X)
				{
					const FIntPoint Coord = Middle + FIntPoint(X, Y);
					if (FMath::Max(FMath::Abs(X), FMath::Abs(Y)) == Ring && !Tiles.Contains(Coord))
					{
						LoadTile(Coord);
						++Loaded;
					}
				}
			}
		}
		if (Tiles.Num() > MaxMapTiles)
		{
			for (auto It = Tiles.CreateIterator(); It && Tiles.Num() > MaxMapTiles - 32; ++It)
			{
				if (FMath::Max(FMath::Abs(It.Key().X - Middle.X), FMath::Abs(It.Key().Y - Middle.Y)) > Reach)
				{
					It.RemoveCurrent();
				}
			}
		}
	}
	const double Now = FPlatformTime::Seconds();
	if (Now >= NextPlaces)
	{
		NextPlaces = Now + 3.0;
		if (FVector2D::Distance(AreasCentre, CentreCm) > AreaStepCm)
		{
			AreasCentre = CentreCm;
			NoteAreas();
		}
		NotePlaces();
	}
}

void UBharatMapSubsystem::NotePlaces()
{
	// The city streams in around the player, so a place stays on the map once it has been near.
	auto Note = [this](const AActor* Actor, const FString& Id, const FText& Name, EBharatMapMarker Kind)
	{
		bool bKnown = false;
		PlaceIds.Add(Id, &bKnown);
		if (!bKnown)
		{
			FBharatMapPlace& Place = Places.AddDefaulted_GetRef();
			Place.Id = Id;
			Place.Name = Name;
			Place.Kind = Kind;
			Place.Location = Actor->GetActorLocation();
		}
	};
	const UWorld* World = GetWorld();
	const UGameInstance* Game = World->GetGameInstance();
	const UBharatContentSubsystem* Content = Game ? Game->GetSubsystem<UBharatContentSubsystem>() : nullptr;
	for (TActorIterator<ABharatShopActor> It(World); It; ++It)
	{
		const FBharatShopRow* Row = Content ? Content->FindRow<FBharatShopRow>(BharatEconomyTables::Shops, It->ShopId) : nullptr;
		if (Row)
		{
			Note(*It, TEXT("shop:") + Row->Id, FText::FromString(Row->DisplayName), EBharatMapMarker::Shop);
		}
	}
	for (TActorIterator<ABharatJobPoint> It(World); It; ++It)
	{
		if (!It->DisplayName.IsEmpty())
		{
			Note(*It, TEXT("job:") + It->GetName(), It->DisplayName, EBharatMapMarker::Job);
		}
	}
	for (TActorIterator<ABharatSafeZoneVolume> It(World); It; ++It)
	{
		const TCHAR* Key = TEXT("Map.Safe.SpawnStation");
		switch (It->GetKind())
		{
		case EBharatSafeZoneKind::SpawnStation: break;
		case EBharatSafeZoneKind::Hospital: Key = TEXT("Map.Safe.Hospital"); break;
		case EBharatSafeZoneKind::PlaceOfWorship: Key = TEXT("Map.Safe.PlaceOfWorship"); break;
		case EBharatSafeZoneKind::JobCentre: Key = TEXT("Map.Safe.JobCentre"); break;
		case EBharatSafeZoneKind::PlayerHome: continue;
		}
		Note(*It, TEXT("safe:") + It->GetName(), BharatText::Get(Key), EBharatMapMarker::SafeZone);
	}
	TArray<AActor*> Stations;
	UGameplayStatics::GetAllActorsWithTag(World, PoliceStationTag, Stations);
	for (const AActor* Station : Stations)
	{
		Note(Station, TEXT("police:") + Station->GetName(), BharatText::Get(TEXT("Map.PoliceStation")), EBharatMapMarker::Police);
	}
	if (const UBharatHistorySubsystem* History = UBharatHistorySubsystem::Get(World))
	{
		for (TActorIterator<ABharatHeritageSite> It(World); It; ++It)
		{
			FBharatHistoryPlaceRow Row;
			if (History->GetPlace(It->PlaceId, Row))
			{
				Note(*It, TEXT("site:") + Row.Id, FText::FromString(Row.DisplayName), EBharatMapMarker::Heritage);
			}
		}
	}
}

void UBharatMapSubsystem::NoteAreas()
{
	Areas.Reset();
	const UBharatZoneSubsystem* Zones = GetWorld()->GetSubsystem<UBharatZoneSubsystem>();
	if (!Zones)
	{
		return;
	}
	for (int32 Y = -AreaGrid; Y <= AreaGrid; ++Y)
	{
		for (int32 X = -AreaGrid; X <= AreaGrid; ++X)
		{
			const FVector2D At = AreasCentre + FVector2D(X, Y) * AreaStepCm;
			const EBharatZone Zone = Zones->GetZoneAt(FVector(At, 0.0));
			if (Zone == EBharatZone::None)
			{
				continue;
			}
			FArea* Area = Areas.FindByPredicate([Zone](const FArea& Each) { return Each.Zone == Zone; });
			if (!Area)
			{
				Area = &Areas.AddDefaulted_GetRef();
				Area->Zone = Zone;
			}
			Area->Centre += At;
			++Area->Samples;
		}
	}
	for (FArea& Area : Areas)
	{
		Area.Centre /= Area.Samples;
	}
}

TArray<FBharatMapPlace> UBharatMapSubsystem::Search(const FString& Text, const FVector& From, int32 MaxResults) const
{
	const FString Wanted = Text.TrimStartAndEnd();
	TArray<FBharatMapPlace> Found = Places.FilterByPredicate([&Wanted](const FBharatMapPlace& Place)
	{
		return !Wanted.IsEmpty() && (Place.Name.ToString().Contains(Wanted) || BharatText::Get(LabelKeyFor(Place.Kind)).ToString().Contains(Wanted));
	});
	Found.Sort([&From](const FBharatMapPlace& A, const FBharatMapPlace& B) { return FVector::DistSquared(A.Location, From) < FVector::DistSquared(B.Location, From); });
	Found.SetNum(FMath::Min(Found.Num(), MaxResults));
	return Found;
}

void UBharatMapSubsystem::SetDestination(const FText& Name, const FVector& Location)
{
	bHasDestination = true;
	DestinationName = Name;
	Destination = Location;
	Route.Reset();
	RoutedTiles = 0;
}

void UBharatMapSubsystem::ClearDestination()
{
	bHasDestination = false;
	Route.Reset();
}

void UBharatMapSubsystem::UpdateRoute(const FVector& From)
{
	if (!bHasDestination)
	{
		return;
	}
	const FVector2f Here(static_cast<float>(From.X), static_cast<float>(From.Y));
	if (FVector::Dist2D(From, Destination) < 1500.0)
	{
		ClearDestination();
		return;
	}
	float Off = UE_MAX_FLT;
	for (int32 Index = 1; Index < Route.Num(); ++Index)
	{
		FVector2f Closest;
		Off = FMath::Min(Off, DistanceToSegment(Here, Route[Index - 1], Route[Index], Closest));
	}
	// Nothing new has loaded and the player has hardly moved: the last answer still stands.
	const bool bSameStart = RoutedTiles == Tiles.Num() && FVector2f::Distance(Here, RoutedFrom) < RerouteCm;
	if (Off < RerouteCm || (bSameStart && RoutedTiles > 0))
	{
		return;
	}
	TArray<FBharatMapRoad> Roads;
	for (const TPair<FIntPoint, FTileRoads>& Tile : Tiles)
	{
		Roads.Append(Tile.Value.Roads);
	}
	const FVector2f There(static_cast<float>(Destination.X), static_cast<float>(Destination.Y));
	Route = FindRoute(Roads, Here, There);
	if (Route.Num() == 0)
	{
		// The streets between are not loaded: a straight line still shows the way.
		Route = { Here, There };
	}
	RoutedFrom = Here;
	RoutedTiles = Tiles.Num();
}

float UBharatMapSubsystem::GetRouteLengthM() const
{
	float Length = 0.f;
	for (int32 Index = 1; Index < Route.Num(); ++Index)
	{
		Length += FVector2f::Distance(Route[Index - 1], Route[Index]);
	}
	return Length / 100.f;
}

TArray<FVector2f> UBharatMapSubsystem::FindRoute(const TArray<FBharatMapRoad>& Roads, const FVector2f& From, const FVector2f& To)
{
	struct FNode
	{
		FVector2f Place = FVector2f::ZeroVector;
		TArray<int32> RoadsFrom;
	};
	TArray<FNode> Nodes;
	TMap<FIntPoint, TArray<int32>> Cells;
	auto NodeAt = [&Nodes, &Cells](const FVector2f& Place)
	{
		const FIntPoint Cell(FMath::FloorToInt(Place.X / JoinCm), FMath::FloorToInt(Place.Y / JoinCm));
		for (int32 Y = -1; Y <= 1; ++Y)
		{
			for (int32 X = -1; X <= 1; ++X)
			{
				if (const TArray<int32>* Near = Cells.Find(Cell + FIntPoint(X, Y)))
				{
					for (const int32 Index : *Near)
					{
						if (FVector2f::Distance(Nodes[Index].Place, Place) <= JoinCm)
						{
							return Index;
						}
					}
				}
			}
		}
		const int32 New = Nodes.AddDefaulted();
		Nodes[New].Place = Place;
		Cells.FindOrAdd(Cell).Add(New);
		return New;
	};

	TArray<FIntPoint> Ends;
	TArray<float> Lengths;
	int32 StartRoad = INDEX_NONE;
	int32 EndRoad = INDEX_NONE;
	float StartBest = UE_MAX_FLT;
	float EndBest = UE_MAX_FLT;
	for (int32 Index = 0; Index < Roads.Num(); ++Index)
	{
		const TArray<FVector2f>& Points = Roads[Index].Points;
		const FIntPoint Pair(NodeAt(Points[0]), NodeAt(Points.Last()));
		Ends.Add(Pair);
		Nodes[Pair.X].RoadsFrom.Add(Index);
		if (!Roads[Index].bOneWay && Pair.X != Pair.Y)
		{
			Nodes[Pair.Y].RoadsFrom.Add(Index);
		}
		float Length = 0.f;
		for (int32 Step = 1; Step < Points.Num(); ++Step)
		{
			FVector2f Closest;
			Length += FVector2f::Distance(Points[Step - 1], Points[Step]);
			if (const float D = DistanceToSegment(From, Points[Step - 1], Points[Step], Closest); D < StartBest)
			{
				StartBest = D;
				StartRoad = Index;
			}
			if (const float D = DistanceToSegment(To, Points[Step - 1], Points[Step], Closest); D < EndBest)
			{
				EndBest = D;
				EndRoad = Index;
			}
		}
		Lengths.Add(Length);
	}
	if (StartRoad == INDEX_NONE || EndRoad == INDEX_NONE)
	{
		return {};
	}
	if (StartRoad == EndRoad)
	{
		return { From, To };
	}

	// Dijkstra from the near ends of the starting road to either end of the last one.
	struct FOpen
	{
		float Cost;
		int32 Node;
		bool operator<(const FOpen& Other) const { return Cost < Other.Cost; }
	};
	TArray<float> Cost;
	TArray<int32> Via;
	TArray<int32> Previous;
	Cost.Init(UE_MAX_FLT, Nodes.Num());
	Via.Init(INDEX_NONE, Nodes.Num());
	Previous.Init(INDEX_NONE, Nodes.Num());
	TArray<FOpen> Open;
	auto Reach = [&Cost, &Via, &Previous, &Open](int32 Node, float NewCost, int32 Road, int32 FromNode)
	{
		if (NewCost < Cost[Node])
		{
			Cost[Node] = NewCost;
			Via[Node] = Road;
			Previous[Node] = FromNode;
			Open.HeapPush({ NewCost, Node });
		}
	};
	Reach(Ends[StartRoad].Y, FVector2f::Distance(From, Nodes[Ends[StartRoad].Y].Place), INDEX_NONE, INDEX_NONE);
	if (!Roads[StartRoad].bOneWay)
	{
		Reach(Ends[StartRoad].X, FVector2f::Distance(From, Nodes[Ends[StartRoad].X].Place), INDEX_NONE, INDEX_NONE);
	}
	int32 Goal = INDEX_NONE;
	while (Open.Num() > 0)
	{
		FOpen Next;
		Open.HeapPop(Next);
		if (Next.Cost > Cost[Next.Node])
		{
			continue;
		}
		if (Next.Node == Ends[EndRoad].X || (Next.Node == Ends[EndRoad].Y && !Roads[EndRoad].bOneWay))
		{
			Goal = Next.Node;
			break;
		}
		for (const int32 Road : Nodes[Next.Node].RoadsFrom)
		{
			const int32 Other = Ends[Road].X == Next.Node ? Ends[Road].Y : Ends[Road].X;
			Reach(Other, Next.Cost + Lengths[Road], Road, Next.Node);
		}
	}
	if (Goal == INDEX_NONE)
	{
		return {};
	}

	TArray<FVector2f> Backwards = { To };
	for (int32 Node = Goal; Node != INDEX_NONE; Node = Previous[Node])
	{
		const int32 Road = Via[Node];
		if (Road == INDEX_NONE)
		{
			Backwards.Add(Nodes[Node].Place);
			break;
		}
		const TArray<FVector2f>& Points = Roads[Road].Points;
		const bool bForward = Ends[Road].Y == Node;
		for (int32 Step = 0; Step < Points.Num(); ++Step)
		{
			Backwards.Add(bForward ? Points[Points.Num() - 1 - Step] : Points[Step]);
		}
	}
	Backwards.Add(From);
	Algo::Reverse(Backwards);
	return Backwards;
}

bool UBharatMapSubsystem::ClipToCircle(FVector2f& A, FVector2f& B, const FVector2f& Centre, float Radius)
{
	const FVector2f D = B - A;
	const FVector2f F = A - Centre;
	const float QA = FVector2f::DotProduct(D, D);
	const float QC = FVector2f::DotProduct(F, F) - Radius * Radius;
	if (QA < UE_SMALL_NUMBER)
	{
		return QC <= 0.f;
	}
	const float QB = 2.f * FVector2f::DotProduct(F, D);
	const float Root = QB * QB - 4.f * QA * QC;
	if (Root < 0.f)
	{
		return false;
	}
	const float Near = FMath::Max(0.f, (-QB - FMath::Sqrt(Root)) / (2.f * QA));
	const float Far = FMath::Min(1.f, (-QB + FMath::Sqrt(Root)) / (2.f * QA));
	if (Near >= Far)
	{
		return false;
	}
	const FVector2f Start = A;
	A = Start + D * Near;
	B = Start + D * Far;
	return true;
}

void UBharatMapSubsystem::DrawLine(FBharatPainter& Painter, const FBharatMapView& View, const TArray<FVector2f>& WorldPoints, const FLinearColor& Colour, float Width) const
{
	const FVector2f Size = Painter.Size();
	TArray<FVector2f> Run;
	for (int32 Index = 1; Index < WorldPoints.Num(); ++Index)
	{
		FVector2f A = View.ToLocal(FVector2D(WorldPoints[Index - 1]), Size);
		FVector2f B = View.ToLocal(FVector2D(WorldPoints[Index]), Size);
		const bool bInside = View.ClipRadius > 0.f
			? ClipToCircle(A, B, Size * 0.5f, View.ClipRadius)
			: FMath::Max(A.X, B.X) >= 0.f && FMath::Min(A.X, B.X) <= Size.X && FMath::Max(A.Y, B.Y) >= 0.f && FMath::Min(A.Y, B.Y) <= Size.Y;
		if (!bInside)
		{
			Painter.Line(Run, Colour, Width);
			Run.Reset();
			continue;
		}
		if (Run.Num() > 0 && !Run.Last().Equals(A, 0.1f))
		{
			Painter.Line(Run, Colour, Width);
			Run.Reset();
		}
		if (Run.Num() == 0)
		{
			Run.Add(A);
		}
		Run.Add(B);
	}
	Painter.Line(Run, Colour, Width);
}

void UBharatMapSubsystem::Draw(FBharatPainter& Painter, const FBharatMapView& View, bool bDetailed) const
{
	const FVector2f Size = Painter.Size();
	const FLinearColor Road = UBharatUIStyle::Colour(EBharatUIColour::MapRoad);
	for (const TPair<FIntPoint, FTileRoads>& Tile : Tiles)
	{
		for (const FBharatMapRoad& Each : Tile.Value.Roads)
		{
			DrawLine(Painter, View, Each.Points, Road, FMath::Clamp(Each.WidthM * 100.f / View.CmPerUnit, 1.f, 10.f));
		}
	}
	Painter.NextLayer();
	if (bHasDestination)
	{
		DrawLine(Painter, View, Route, UBharatUIStyle::Colour(EBharatUIColour::Saffron), 3.f);
	}
	if (bDetailed)
	{
		for (const FArea& Area : Areas)
		{
			if (const UBharatZoneSubsystem* Zones = GetWorld()->GetSubsystem<UBharatZoneSubsystem>())
			{
				Painter.Text(Zones->GetZoneDisplayName(Area.Zone), View.ToLocal(Area.Centre, Size), UBharatUIStyle::Label(13.f, true), UBharatUIStyle::Colour(EBharatUIColour::Paper), true);
				// Zones with turf blocks at launch (data/tables/zones.json) carry the warning triangle.
				if (Area.Zone == EBharatZone::BazaarLanes || Area.Zone == EBharatZone::SeaFace || Area.Zone == EBharatZone::ChawlBlocks || Area.Zone == EBharatZone::HarbourDocks)
				{
					Painter.Shape(EBharatShape::Triangle, View.ToLocal(Area.Centre, Size) + FVector2f(0.f, 18.f), 7.f, UBharatUIStyle::Colour(EBharatUIColour::Siren));
				}
			}
		}
	}
	Painter.NextLayer();
	const float MarkerSize = bDetailed ? 7.f : 4.5f;
	for (const FBharatMapPlace& Place : Places)
	{
		const FVector2f At = View.ToLocal(FVector2D(Place.Location), Size);
		const bool bInside = View.ClipRadius > 0.f ? FVector2f::Distance(At, Size * 0.5f) < View.ClipRadius - MarkerSize : At.X > 0.f && At.Y > 0.f && At.X < Size.X && At.Y < Size.Y;
		if (bInside)
		{
			Painter.Shape(ShapeFor(Place.Kind), At, MarkerSize, UBharatUIStyle::Colour(ColourFor(Place.Kind)));
		}
	}
	if (bHasDestination)
	{
		FVector2f At = View.ToLocal(FVector2D(Destination), Size);
		if (View.ClipRadius > 0.f && FVector2f::Distance(At, Size * 0.5f) > View.ClipRadius - 6.f)
		{
			// Out of the minimap: pinned to its edge in the right direction.
			At = Size * 0.5f + (At - Size * 0.5f).GetSafeNormal() * (View.ClipRadius - 6.f);
		}
		Painter.Shape(EBharatShape::Star, At, bDetailed ? 9.f : 6.f, UBharatUIStyle::Colour(EBharatUIColour::Saffron));
	}
}
