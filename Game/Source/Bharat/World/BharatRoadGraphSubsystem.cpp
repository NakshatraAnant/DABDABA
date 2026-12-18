// Copyright [Working title]. All rights reserved.

#include "World/BharatRoadGraphSubsystem.h"

#include "Core/BharatContentSubsystem.h"
#include "Core/BharatTimeSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Misc/DateTime.h"
#include "Misc/Paths.h"
#include "World/BharatWorldTypes.h"

void UBharatRoadGraphSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Loader = MakeShared<FBharatRoadGraphFileLoader>(GetDefaultRoadsDirectory());
}

void UBharatRoadGraphSubsystem::Deinitialize()
{
	Tiles.Reset();
	UseOrder.Reset();
	Loader.Reset();
	Super::Deinitialize();
}

FString UBharatRoadGraphSubsystem::GetDefaultRoadsDirectory() const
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

void UBharatRoadGraphSubsystem::SetLoader(TSharedPtr<IBharatRoadGraphLoader> InLoader)
{
	Loader = MoveTemp(InLoader);
	Tiles.Reset();
	UseOrder.Reset();
	ReportedErrors.Reset();
}

const FBharatRoadTile& UBharatRoadGraphSubsystem::GetTile(const FIntPoint& Coord)
{
	if (const TSharedPtr<FBharatRoadTile>* Found = Tiles.Find(Coord))
	{
		UseOrder.Remove(Coord);
		UseOrder.Add(Coord);
		return **Found;
	}
	TSharedPtr<FBharatRoadTile> Tile = MakeShared<FBharatRoadTile>();
	Tile->Coord = Coord;
	FString Error;
	if (Loader.IsValid() && !Loader->LoadTile(Coord, *Tile, Error))
	{
		*Tile = FBharatRoadTile();
		Tile->Coord = Coord;
		if (!Error.IsEmpty() && !ReportedErrors.Contains(Coord))
		{
			ReportedErrors.Add(Coord);
			UE_LOG(LogBharatTraffic, Error, TEXT("Road graph tile (%d,%d) is broken and was skipped: %s"), Coord.X, Coord.Y, *Error);
		}
	}
	Tiles.Add(Coord, Tile);
	UseOrder.Add(Coord);
	TrimCache();
	return *Tile;
}

void UBharatRoadGraphSubsystem::TrimCache()
{
	while (UseOrder.Num() > MaxCachedTiles)
	{
		Tiles.Remove(UseOrder[0]);
		UseOrder.RemoveAt(0);
	}
}

float UBharatRoadGraphSubsystem::GetTileSizeCm() const
{
	return FBharatWorldStatics::GetSettings(this).TileSizeM * 100.f;
}

FIntPoint UBharatRoadGraphSubsystem::TileAt(const FVector& WorldCm) const
{
	const bharat::rules::FTileCoord Coord = bharat::rules::TileForPosition(WorldCm.X / 100.0, WorldCm.Y / 100.0, FBharatWorldStatics::GetSettings(this).TileSizeM);
	return FIntPoint(Coord.X, Coord.Y);
}

FBharatLaneHit UBharatRoadGraphSubsystem::FindNearestLane(const FVector& WorldCm, float MaxDistanceCm)
{
	FBharatLaneHit Best;
	double BestDistSq = static_cast<double>(MaxDistanceCm) * MaxDistanceCm;
	const FIntPoint Centre = TileAt(WorldCm);
	for (int32 DY = -1; DY <= 1; ++DY)
	{
		for (int32 DX = -1; DX <= 1; ++DX)
		{
			const FIntPoint Coord(Centre.X + DX, Centre.Y + DY);
			const FBharatRoadTile& Tile = GetTile(Coord);
			for (int32 LaneIndex = 0; LaneIndex < Tile.Lanes.Num(); ++LaneIndex)
			{
				const FBharatRoadLane& Lane = Tile.Lanes[LaneIndex];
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

bool UBharatRoadGraphSubsystem::IsNoParking(const FVector& WorldCm)
{
	const FBharatRoadTile& Tile = GetTile(TileAt(WorldCm));
	for (const FBharatNoParkingArea& Area : Tile.NoParking)
	{
		if (Area.Contains(WorldCm))
		{
			return true;
		}
	}
	return false;
}

double UBharatRoadGraphSubsystem::GetServerSecondsPrecise() const
{
	const UBharatTimeSubsystem* Time = GetWorld() ? GetWorld()->GetSubsystem<UBharatTimeSubsystem>() : nullptr;
	const FDateTime Now = FDateTime::UtcNow();
	const double Fraction = static_cast<double>(Now.GetMillisecond()) / 1000.0;
	if (!Time)
	{
		return static_cast<double>(Now.ToUnixTimestamp()) + Fraction;
	}
	return static_cast<double>(Time->GetServerUnixSeconds()) + Fraction;
}

bharat::rules::FSignalState UBharatRoadGraphSubsystem::GetSignalState(const FBharatRoadSignal& Signal, int32 Group, double ServerSeconds) const
{
	const UWorld* World = GetWorld();
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	const UBharatContentSubsystem* Content = GameInstance ? GameInstance->GetSubsystem<UBharatContentSubsystem>() : nullptr;
	const UDataTable* Plans = Content ? Content->GetTable(BharatWorldTables::SignalPlans) : nullptr;

	bharat::rules::FSignalPlan Plan;
	Plan.GreenSeconds = {30, 25};
	if (Plans)
	{
		const FBharatTrafficSettingsRow& Settings = FBharatWorldStatics::GetSettings(this);
		const FBharatGameTime GameTime = UBharatTimeSubsystem::ToGameTime(static_cast<int64>(ServerSeconds));
		const bool bRush = bharat::rules::IsRushHour(static_cast<double>(GameTime.Hour) + GameTime.Minute / 60.0, Settings.ToRushHours());
		const FBharatSignalPlanRow* Row = nullptr;
		if (bRush)
		{
			Row = Plans->FindRow<FBharatSignalPlanRow>(FName(*(Signal.Plan.ToString() + TEXT("_rush"))), TEXT("Signal"), false);
		}
		if (!Row)
		{
			Row = Plans->FindRow<FBharatSignalPlanRow>(Signal.Plan, TEXT("Signal"), false);
		}
		if (Row && Row->GreenS.Num() > 0)
		{
			Plan = Row->ToPlan();
		}
	}
	const int32 Offset = Signal.OffsetSeconds != INDEX_NONE
		? Signal.OffsetSeconds
		: bharat::rules::DefaultSignalOffset(bharat::rules::HashId(TCHAR_TO_UTF8(*Signal.JunctionId)), bharat::rules::SignalCycleSeconds(Plan));
	return bharat::rules::SignalStateAt(Plan, Group, ServerSeconds, Offset);
}

EBharatSignalLight UBharatRoadGraphSubsystem::ToLight(bharat::rules::ESignalLight Light)
{
	switch (Light)
	{
	case bharat::rules::ESignalLight::Green:
		return EBharatSignalLight::Green;
	case bharat::rules::ESignalLight::Amber:
		return EBharatSignalLight::Amber;
	default:
		return EBharatSignalLight::Red;
	}
}

EBharatSignalLight UBharatRoadGraphSubsystem::GetSignalLight(FIntPoint Tile, const FString& SignalId, int32 Group, float& OutSecondsRemaining)
{
	OutSecondsRemaining = 0.f;
	const FBharatRoadTile& RoadTile = GetTile(Tile);
	for (const FBharatRoadSignal& Signal : RoadTile.Signals)
	{
		if (Signal.Id == SignalId)
		{
			const bharat::rules::FSignalState State = GetSignalState(Signal, Group, GetServerSecondsPrecise());
			OutSecondsRemaining = static_cast<float>(State.SecondsRemaining);
			return ToLight(State.Light);
		}
	}
	return EBharatSignalLight::Red;
}

#if BHARAT_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GBharatRoadsInfoCommand(
	TEXT("Bharat.Traffic.Roads"),
	TEXT("Bharat.Traffic.Roads <x> <y>: loads a road graph tile and prints its lanes, signals and their current lights."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UBharatRoadGraphSubsystem* Roads = World ? World->GetSubsystem<UBharatRoadGraphSubsystem>() : nullptr;
		if (!Roads || Args.Num() < 2)
		{
			return;
		}
		const FIntPoint Coord(FCString::Atoi(*Args[0]), FCString::Atoi(*Args[1]));
		const FBharatRoadTile& Tile = Roads->GetTile(Coord);
		UE_LOG(LogBharatTraffic, Display, TEXT("Tile (%d,%d): %d lanes (%.0f m), %d signals, %d footpaths, %d no-parking areas (dir %s)"),
			Coord.X, Coord.Y, Tile.Lanes.Num(), Tile.TotalLaneLengthCm / 100.f, Tile.Signals.Num(), Tile.Footpaths.Num(), Tile.NoParking.Num(),
			*Roads->GetDefaultRoadsDirectory());
		const double Now = Roads->GetServerSecondsPrecise();
		for (const FBharatRoadSignal& Signal : Tile.Signals)
		{
			const bharat::rules::FSignalState State = Roads->GetSignalState(Signal, 0, Now);
			UE_LOG(LogBharatTraffic, Display, TEXT("  signal %s plan %s group0 %s for %.1f s"), *Signal.Id, *Signal.Plan.ToString(),
				*StaticEnum<EBharatSignalLight>()->GetNameStringByValue(static_cast<int64>(UBharatRoadGraphSubsystem::ToLight(State.Light))), State.SecondsRemaining);
		}
	}));
#endif
