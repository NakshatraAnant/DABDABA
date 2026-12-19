// Copyright DABDABA. All rights reserved.

#include "World/DabdabaRoadGraphSubsystem.h"

#include "Core/DabdabaContentSubsystem.h"
#include "Core/DabdabaTimeSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Misc/DateTime.h"
#include "Misc/Paths.h"
#include "World/DabdabaWorldTypes.h"

void UDabdabaRoadGraphSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Loader = MakeShared<FDabdabaRoadGraphFileLoader>(GetDefaultRoadsDirectory());
}

void UDabdabaRoadGraphSubsystem::Deinitialize()
{
	Tiles.Reset();
	UseOrder.Reset();
	Loader.Reset();
	Super::Deinitialize();
}

FString UDabdabaRoadGraphSubsystem::GetDefaultRoadsDirectory() const
{
	const UWorld* World = GetWorld();
	FString MapName = World ? World->GetMapName() : FString(TEXT("Mumbai"));
	// PIE prefixes map names (UEDPIE_0_Mumbai_WP); the export folder uses the plain name.
	if (World)
	{
		MapName.RemoveFromStart(World->StreamingLevelsPrefix);
	}
	return FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Data"), TEXT("Roads"), MapName);
}

void UDabdabaRoadGraphSubsystem::SetLoader(TSharedPtr<IDabdabaRoadGraphLoader> InLoader)
{
	Loader = MoveTemp(InLoader);
	Tiles.Reset();
	UseOrder.Reset();
	ReportedErrors.Reset();
}

const FDabdabaRoadTile& UDabdabaRoadGraphSubsystem::GetTile(const FIntPoint& Coord)
{
	if (const TSharedPtr<FDabdabaRoadTile>* Found = Tiles.Find(Coord))
	{
		UseOrder.Remove(Coord);
		UseOrder.Add(Coord);
		return **Found;
	}
	TSharedPtr<FDabdabaRoadTile> Tile = MakeShared<FDabdabaRoadTile>();
	Tile->Coord = Coord;
	FString Error;
	if (Loader.IsValid() && !Loader->LoadTile(Coord, *Tile, Error))
	{
		*Tile = FDabdabaRoadTile();
		Tile->Coord = Coord;
		if (!Error.IsEmpty() && !ReportedErrors.Contains(Coord))
		{
			ReportedErrors.Add(Coord);
			UE_LOG(LogDabdabaTraffic, Error, TEXT("Road graph tile (%d,%d) is broken and was skipped: %s"), Coord.X, Coord.Y, *Error);
		}
	}
	Tiles.Add(Coord, Tile);
	UseOrder.Add(Coord);
	TrimCache();
	return *Tile;
}

void UDabdabaRoadGraphSubsystem::TrimCache()
{
	while (UseOrder.Num() > MaxCachedTiles)
	{
		Tiles.Remove(UseOrder[0]);
		UseOrder.RemoveAt(0);
	}
}

float UDabdabaRoadGraphSubsystem::GetTileSizeCm() const
{
	return FDabdabaWorldStatics::GetSettings(this).TileSizeM * 100.f;
}

FIntPoint UDabdabaRoadGraphSubsystem::TileAt(const FVector& WorldCm) const
{
	const dabdaba::rules::FTileCoord Coord = dabdaba::rules::TileForPosition(WorldCm.X / 100.0, WorldCm.Y / 100.0, FDabdabaWorldStatics::GetSettings(this).TileSizeM);
	return FIntPoint(Coord.X, Coord.Y);
}

FDabdabaLaneHit UDabdabaRoadGraphSubsystem::FindNearestLane(const FVector& WorldCm, float MaxDistanceCm)
{
	FDabdabaLaneHit Best;
	double BestDistSq = static_cast<double>(MaxDistanceCm) * MaxDistanceCm;
	const FIntPoint Centre = TileAt(WorldCm);
	for (int32 DY = -1; DY <= 1; ++DY)
	{
		for (int32 DX = -1; DX <= 1; ++DX)
		{
			const FIntPoint Coord(Centre.X + DX, Centre.Y + DY);
			const FDabdabaRoadTile& Tile = GetTile(Coord);
			for (int32 LaneIndex = 0; LaneIndex < Tile.Lanes.Num(); ++LaneIndex)
			{
				const FDabdabaRoadLane& Lane = Tile.Lanes[LaneIndex];
				float Along = 0.f;
				FVector Direction;
				const double DistSq = Lane.Line.Closest(WorldCm, Along, Direction);
				if (DistSq < BestDistSq)
				{
					BestDistSq = DistSq;
					Best.Tile = Coord;
					Best.LaneIndex = LaneIndex;
					Best.DistanceAlong = Along;
					Best.Direction = Direction;
					Best.LateralDistanceCm = static_cast<float>(FMath::Sqrt(DistSq));
					Best.Lane = &Lane;
				}
			}
		}
	}
	return Best;
}

bool UDabdabaRoadGraphSubsystem::IsNoParking(const FVector& WorldCm)
{
	const FDabdabaRoadTile& Tile = GetTile(TileAt(WorldCm));
	for (const FDabdabaNoParkingArea& Area : Tile.NoParking)
	{
		if (Area.Contains(WorldCm))
		{
			return true;
		}
	}
	return false;
}

double UDabdabaRoadGraphSubsystem::GetServerSecondsPrecise() const
{
	const UDabdabaTimeSubsystem* Time = GetWorld() ? GetWorld()->GetSubsystem<UDabdabaTimeSubsystem>() : nullptr;
	const FDateTime Now = FDateTime::UtcNow();
	const double Fraction = static_cast<double>(Now.GetMillisecond()) / 1000.0;
	if (!Time)
	{
		return static_cast<double>(Now.ToUnixTimestamp()) + Fraction;
	}
	return static_cast<double>(Time->GetServerUnixSeconds()) + Fraction;
}

dabdaba::rules::FSignalState UDabdabaRoadGraphSubsystem::GetSignalState(const FDabdabaRoadSignal& Signal, int32 Group, double ServerSeconds) const
{
	const UWorld* World = GetWorld();
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	const UDabdabaContentSubsystem* Content = GameInstance ? GameInstance->GetSubsystem<UDabdabaContentSubsystem>() : nullptr;
	const UDataTable* Plans = Content ? Content->GetTable(DabdabaWorldTables::SignalPlans) : nullptr;

	dabdaba::rules::FSignalPlan Plan;
	Plan.GreenSeconds = {30, 25};
	if (Plans)
	{
		const FDabdabaTrafficSettingsRow& Settings = FDabdabaWorldStatics::GetSettings(this);
		const FDabdabaGameTime GameTime = UDabdabaTimeSubsystem::ToGameTime(static_cast<int64>(ServerSeconds));
		const bool bRush = dabdaba::rules::IsRushHour(static_cast<double>(GameTime.Hour) + GameTime.Minute / 60.0, Settings.ToRushHours());
		const FDabdabaSignalPlanRow* Row = nullptr;
		if (bRush)
		{
			Row = Plans->FindRow<FDabdabaSignalPlanRow>(FName(*(Signal.Plan.ToString() + TEXT("_rush"))), TEXT("Signal"), false);
		}
		if (!Row)
		{
			Row = Plans->FindRow<FDabdabaSignalPlanRow>(Signal.Plan, TEXT("Signal"), false);
		}
		if (Row && Row->GreenS.Num() > 0)
		{
			Plan = Row->ToPlan();
		}
	}
	const int32 Offset = Signal.OffsetSeconds != INDEX_NONE
		? Signal.OffsetSeconds
		: dabdaba::rules::DefaultSignalOffset(dabdaba::rules::HashId(TCHAR_TO_UTF8(*Signal.JunctionId)), dabdaba::rules::SignalCycleSeconds(Plan));
	return dabdaba::rules::SignalStateAt(Plan, Group, ServerSeconds, Offset);
}

EDabdabaSignalLight UDabdabaRoadGraphSubsystem::ToLight(dabdaba::rules::ESignalLight Light)
{
	switch (Light)
	{
	case dabdaba::rules::ESignalLight::Green:
		return EDabdabaSignalLight::Green;
	case dabdaba::rules::ESignalLight::Amber:
		return EDabdabaSignalLight::Amber;
	default:
		return EDabdabaSignalLight::Red;
	}
}

EDabdabaSignalLight UDabdabaRoadGraphSubsystem::GetSignalLight(FIntPoint Tile, const FString& SignalId, int32 Group, float& OutSecondsRemaining)
{
	OutSecondsRemaining = 0.f;
	const FDabdabaRoadTile& RoadTile = GetTile(Tile);
	for (const FDabdabaRoadSignal& Signal : RoadTile.Signals)
	{
		if (Signal.Id == SignalId)
		{
			const dabdaba::rules::FSignalState State = GetSignalState(Signal, Group, GetServerSecondsPrecise());
			OutSecondsRemaining = static_cast<float>(State.SecondsRemaining);
			return ToLight(State.Light);
		}
	}
	return EDabdabaSignalLight::Red;
}

#if DABDABA_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GDabdabaRoadsInfoCommand(
	TEXT("Dabdaba.Traffic.Roads"),
	TEXT("Dabdaba.Traffic.Roads <x> <y>: loads a road graph tile and prints its lanes, signals and their current lights."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UDabdabaRoadGraphSubsystem* Roads = World ? World->GetSubsystem<UDabdabaRoadGraphSubsystem>() : nullptr;
		if (!Roads || Args.Num() < 2)
		{
			return;
		}
		const FIntPoint Coord(FCString::Atoi(*Args[0]), FCString::Atoi(*Args[1]));
		const FDabdabaRoadTile& Tile = Roads->GetTile(Coord);
		UE_LOG(LogDabdabaTraffic, Display, TEXT("Tile (%d,%d): %d lanes (%.0f m), %d signals, %d footpaths, %d no-parking areas (dir %s)"),
			Coord.X, Coord.Y, Tile.Lanes.Num(), Tile.TotalLaneLengthCm / 100.f, Tile.Signals.Num(), Tile.Footpaths.Num(), Tile.NoParking.Num(),
			*Roads->GetDefaultRoadsDirectory());
		const double Now = Roads->GetServerSecondsPrecise();
		for (const FDabdabaRoadSignal& Signal : Tile.Signals)
		{
			const dabdaba::rules::FSignalState State = Roads->GetSignalState(Signal, 0, Now);
			UE_LOG(LogDabdabaTraffic, Display, TEXT("  signal %s plan %s group0 %s for %.1f s"), *Signal.Id, *Signal.Plan.ToString(),
				*StaticEnum<EDabdabaSignalLight>()->GetNameStringByValue(static_cast<int64>(UDabdabaRoadGraphSubsystem::ToLight(State.Light))), State.SecondsRemaining);
		}
	}));
#endif
