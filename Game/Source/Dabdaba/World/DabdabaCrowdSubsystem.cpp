// Copyright DABDABA. All rights reserved.

#include "World/DabdabaCrowdSubsystem.h"

#include "Core/DabdabaContentSubsystem.h"
#include "Core/DabdabaTimeSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Platform/DabdabaGraphicsTierSubsystem.h"
#include "Rules/TrafficRules.h"
#include "World/DabdabaCrowdPedestrian.h"
#include "World/DabdabaRoadGraphSubsystem.h"
#include "World/DabdabaWeatherSubsystem.h"
#include "World/DabdabaZoneSubsystem.h"

namespace
{
	constexpr float ReferenceFootpathLengthCm = 120000.f;
}

bool UDabdabaCrowdSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return Super::ShouldCreateSubsystem(Outer) && World && World->GetNetMode() != NM_DedicatedServer && World->IsGameWorld();
}

void UDabdabaCrowdSubsystem::Deinitialize()
{
	for (ADabdabaCrowdPedestrian* Pedestrian : Pool)
	{
		if (IsValid(Pedestrian))
		{
			Pedestrian->Destroy();
		}
	}
	Pool.Reset();
	ActiveTiles.Reset();
	Super::Deinitialize();
}

TStatId UDabdabaCrowdSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDabdabaCrowdSubsystem, STATGROUP_Tickables);
}

EDabdabaCrowdActivity UDabdabaCrowdSubsystem::ActivityFor(EDabdabaCrowdRoutine Routine, int32 GameHour, bool bRaining, bool bHasUmbrella)
{
	if (bRaining && !bHasUmbrella && Routine != EDabdabaCrowdRoutine::Vendor)
	{
		return EDabdabaCrowdActivity::Shelter;
	}
	const int32 H = ((GameHour % 24) + 24) % 24;
	auto In = [H](int32 Start, int32 End) { return H >= Start && H < End; };
	switch (Routine)
	{
	case EDabdabaCrowdRoutine::Commuter:
		if (In(7, 10) || In(17, 21)) return EDabdabaCrowdActivity::Commute;
		if (In(10, 17)) return EDabdabaCrowdActivity::Work;
		return In(21, 24) ? EDabdabaCrowdActivity::Wander : EDabdabaCrowdActivity::Rest;
	case EDabdabaCrowdRoutine::Shopper:
		if (In(10, 13) || In(16, 21)) return EDabdabaCrowdActivity::Shop;
		return In(6, 23) ? EDabdabaCrowdActivity::Wander : EDabdabaCrowdActivity::Rest;
	case EDabdabaCrowdRoutine::Vendor:
		return In(8, 22) ? EDabdabaCrowdActivity::Work : EDabdabaCrowdActivity::Rest;
	case EDabdabaCrowdRoutine::Jogger:
		if (In(5, 8) || In(18, 20)) return EDabdabaCrowdActivity::Exercise;
		return In(8, 22) ? EDabdabaCrowdActivity::Wander : EDabdabaCrowdActivity::Rest;
	case EDabdabaCrowdRoutine::Elder:
		if (In(6, 9)) return EDabdabaCrowdActivity::Exercise;
		if (In(9, 18)) return EDabdabaCrowdActivity::Rest;
		return In(18, 21) ? EDabdabaCrowdActivity::Wander : EDabdabaCrowdActivity::Rest;
	case EDabdabaCrowdRoutine::Student:
		if (In(7, 9) || In(13, 15)) return EDabdabaCrowdActivity::Commute;
		return In(15, 22) ? EDabdabaCrowdActivity::Wander : EDabdabaCrowdActivity::Rest;
	default:
		return EDabdabaCrowdActivity::Wander;
	}
}

int32 UDabdabaCrowdSubsystem::GetGameHour() const
{
	const UDabdabaTimeSubsystem* Time = GetWorld() ? GetWorld()->GetSubsystem<UDabdabaTimeSubsystem>() : nullptr;
	return Time ? Time->GetGameTime().Hour : 12;
}

bool UDabdabaCrowdSubsystem::IsRaining() const
{
	const UDabdabaWeatherSubsystem* Weather = GetWorld() ? GetWorld()->GetSubsystem<UDabdabaWeatherSubsystem>() : nullptr;
	return Weather && Weather->GetRainIntensity() > 0.2f;
}

FVector UDabdabaCrowdSubsystem::ChooseGoal(const ADabdabaCrowdPedestrian& Pedestrian, EDabdabaCrowdActivity Activity, uint64 Seed)
{
	UDabdabaRoadGraphSubsystem* Roads = GetWorld()->GetSubsystem<UDabdabaRoadGraphSubsystem>();
	const UDabdabaZoneSubsystem* Zones = GetWorld()->GetSubsystem<UDabdabaZoneSubsystem>();
	const FVector Here = Pedestrian.GetActorLocation();
	if (!Roads || ActiveTiles.Num() == 0)
	{
		return Here;
	}
	// Rest, work and shelter keep people near where they are; the others go somewhere chosen by seed and hour.
	const bool bLocal = Activity == EDabdabaCrowdActivity::Rest || Activity == EDabdabaCrowdActivity::Work || Activity == EDabdabaCrowdActivity::Shelter;
	dabdaba::rules::FTrafficRng Rng(Seed ^ (static_cast<uint64>(GetGameHour()) << 40) ^ static_cast<uint64>(Activity));
	TArray<FIntPoint> Tiles;
	ActiveTiles.GetKeys(Tiles);
	Tiles.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });
	FVector Best = Here;
	double BestScore = -1e30;
	for (int32 Attempt = 0; Attempt < 6; ++Attempt)
	{
		const FIntPoint Tile = bLocal ? Roads->TileAt(Here) : Tiles[Rng.NextIndex(Tiles.Num())];
		const FDabdabaRoadTile& RoadTile = Roads->GetTile(Tile);
		int32 Path = INDEX_NONE;
		float Distance = 0.f;
		if (!FDabdabaTrafficPopulation::PickFootpathSpawn(Rng.NextU64(), Attempt, RoadTile, Path, Distance))
		{
			continue;
		}
		FVector Point;
		FVector Direction;
		RoadTile.Footpaths[Path].Line.Sample(Distance, Point, Direction);
		double Score = -FVector::Dist(Point, Here) * (bLocal ? 1.0 : -0.2);
		// Joggers and evening walkers prefer the sea face; shoppers the bazaar.
		if (Zones)
		{
			const EDabdabaZone Zone = Zones->GetZoneAt(Point);
			if (Activity == EDabdabaCrowdActivity::Exercise && Zone == EDabdabaZone::SeaFace) Score += 1e6;
			if (Activity == EDabdabaCrowdActivity::Shop && Zone == EDabdabaZone::BazaarLanes) Score += 1e6;
			if (Activity == EDabdabaCrowdActivity::Commute && Zone == EDabdabaZone::TerminusSquare) Score += 1e6;
		}
		if (Score > BestScore)
		{
			BestScore = Score;
			Best = Point;
		}
	}
	return Best;
}

bool UDabdabaCrowdSubsystem::IsCrossingOpen(FIntPoint Tile, int32 FootpathIndex)
{
	UDabdabaRoadGraphSubsystem* Roads = GetWorld()->GetSubsystem<UDabdabaRoadGraphSubsystem>();
	if (!Roads)
	{
		return true;
	}
	const FDabdabaRoadTile& RoadTile = Roads->GetTile(Tile);
	if (!RoadTile.Footpaths.IsValidIndex(FootpathIndex))
	{
		return true;
	}
	const FDabdabaFootpath& Path = RoadTile.Footpaths[FootpathIndex];
	if (!Path.bCrossing || !RoadTile.Signals.IsValidIndex(Path.CrossingSignalIndex))
	{
		return true;
	}
	return Roads->GetSignalState(RoadTile.Signals[Path.CrossingSignalIndex], 0, Roads->GetServerSecondsPrecise()).bPedestrianWalk;
}

void UDabdabaCrowdSubsystem::NotifyDanger(const FVector& Location, float RadiusCm, float Seconds)
{
	for (ADabdabaCrowdPedestrian* Pedestrian : Pool)
	{
		if (IsValid(Pedestrian) && Pedestrian->IsInUse() && FVector::DistSquared(Pedestrian->GetActorLocation(), Location) < RadiusCm * RadiusCm)
		{
			Pedestrian->NotifyThreat(Location, Seconds);
		}
	}
}

int32 UDabdabaCrowdSubsystem::GetPedestrianCount() const
{
	int32 Count = 0;
	for (const ADabdabaCrowdPedestrian* Pedestrian : Pool)
	{
		Count += (IsValid(Pedestrian) && Pedestrian->IsInUse()) ? 1 : 0;
	}
	return Count;
}

void UDabdabaCrowdSubsystem::SetEnabled(bool bInEnabled)
{
	bEnabled = bInEnabled;
	if (!bEnabled)
	{
		for (ADabdabaCrowdPedestrian* Pedestrian : Pool)
		{
			if (IsValid(Pedestrian))
			{
				Pedestrian->ReleaseAgent();
			}
		}
		ActiveTiles.Reset();
	}
}

void UDabdabaCrowdSubsystem::SetAgentSuppressed(const FDabdabaTrafficAgentRef& Ref, bool bSuppressed)
{
	if (bSuppressed)
	{
		Suppressed.Add(Ref);
		for (ADabdabaCrowdPedestrian* Pedestrian : Pool)
		{
			if (IsValid(Pedestrian) && Pedestrian->GetAgentRef() == Ref)
			{
				Pedestrian->ReleaseAgent();
			}
		}
	}
	else
	{
		Suppressed.Remove(Ref);
	}
}

bool UDabdabaCrowdSubsystem::FindNearestPedestrian(const FVector& Location, float RadiusCm, FDabdabaTrafficAgentRef& OutRef, FTransform& OutTransform) const
{
	double Best = static_cast<double>(RadiusCm) * RadiusCm;
	bool bFound = false;
	for (const ADabdabaCrowdPedestrian* Pedestrian : Pool)
	{
		if (IsValid(Pedestrian) && Pedestrian->IsInUse())
		{
			const double DistSq = FVector::DistSquared(Pedestrian->GetActorLocation(), Location);
			if (DistSq < Best)
			{
				Best = DistSq;
				OutRef = Pedestrian->GetAgentRef();
				OutTransform = Pedestrian->GetActorTransform();
				bFound = true;
			}
		}
	}
	return bFound;
}

void UDabdabaCrowdSubsystem::Tick(float DeltaTime)
{
	SecondsSinceUpdate += DeltaTime;
	if (bEnabled && SecondsSinceUpdate >= 1.f)
	{
		SecondsSinceUpdate = 0.f;
		UpdateTiles();
	}
}

ADabdabaCrowdPedestrian* UDabdabaCrowdSubsystem::AcquirePedestrian()
{
	for (ADabdabaCrowdPedestrian* Pedestrian : Pool)
	{
		if (IsValid(Pedestrian) && !Pedestrian->IsInUse())
		{
			return Pedestrian;
		}
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.ObjectFlags |= RF_Transient;
	ADabdabaCrowdPedestrian* Spawned = GetWorld()->SpawnActor<ADabdabaCrowdPedestrian>(ADabdabaCrowdPedestrian::StaticClass(), FTransform::Identity, Params);
	if (Spawned)
	{
		Pool.Add(Spawned);
	}
	return Spawned;
}

void UDabdabaCrowdSubsystem::PopulateTile(const FIntPoint& Tile, int64 Epoch, int32 Count)
{
	for (ADabdabaCrowdPedestrian* Pedestrian : Pool)
	{
		if (IsValid(Pedestrian) && Pedestrian->IsInUse() && Pedestrian->GetAgentRef().Tile == Tile)
		{
			Pedestrian->ReleaseAgent();
		}
	}
	UDabdabaRoadGraphSubsystem* Roads = GetWorld()->GetSubsystem<UDabdabaRoadGraphSubsystem>();
	const FDabdabaRoadTile& RoadTile = Roads->GetTile(Tile);
	const FDabdabaTrafficSettingsRow& Settings = FDabdabaWorldStatics::GetSettings(this);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		FDabdabaTrafficAgentRef Ref;
		Ref.Tile = Tile;
		Ref.Epoch = Epoch;
		Ref.Index = Index;
		Ref.bPedestrian = true;
		if (Suppressed.Contains(Ref))
		{
			continue;
		}
		const uint64 Seed = FDabdabaTrafficPopulation::AgentSeed(Settings, Ref);
		int32 Path = INDEX_NONE;
		float Distance = 0.f;
		if (!FDabdabaTrafficPopulation::PickFootpathSpawn(Seed, 0, RoadTile, Path, Distance))
		{
			return;
		}
		if (ADabdabaCrowdPedestrian* Pedestrian = AcquirePedestrian())
		{
			Pedestrian->InitAgent(Ref, Seed, Tile, Path, Distance);
		}
	}
}

void UDabdabaCrowdSubsystem::UpdateTiles()
{
	UWorld* World = GetWorld();
	UDabdabaRoadGraphSubsystem* Roads = World->GetSubsystem<UDabdabaRoadGraphSubsystem>();
	const UDabdabaTimeSubsystem* Time = World->GetSubsystem<UDabdabaTimeSubsystem>();
	if (!Roads || !Time)
	{
		return;
	}
	FVector View = ViewOverride;
	if (!bHasViewOverride)
	{
		if (const APlayerController* PC = World->GetFirstPlayerController())
		{
			FRotator Rotation;
			PC->GetPlayerViewPoint(View, Rotation);
		}
	}
	const FDabdabaTrafficSettingsRow& Settings = FDabdabaWorldStatics::GetSettings(this);
	const int64 Now = Time->GetServerUnixSeconds();
	const int64 Epoch = dabdaba::rules::TrafficEpoch(Now, Settings.EpochSeconds);
	const FDabdabaGameTime GameTime = UDabdabaTimeSubsystem::ToGameTime(Now);
	const UGameInstance* GameInstance = World->GetGameInstance();
	const UDabdabaContentSubsystem* Content = GameInstance ? GameInstance->GetSubsystem<UDabdabaContentSubsystem>() : nullptr;
	const float HourFactor = FDabdabaTrafficPopulation::HourFactor(Content ? Content->GetTable(DabdabaWorldTables::HourlyDensity) : nullptr, GameTime.Hour + GameTime.Minute / 60.f, true);
	const UDabdabaWeatherSubsystem* Weather = World->GetSubsystem<UDabdabaWeatherSubsystem>();
	const double RainFactor = dabdaba::rules::RainDensityFactor(Weather ? Weather->GetRainIntensity() : 0.0, true);
	const UDabdabaZoneSubsystem* Zones = World->GetSubsystem<UDabdabaZoneSubsystem>();
	const UDabdabaGraphicsTierSubsystem* Tier = GameInstance ? GameInstance->GetSubsystem<UDabdabaGraphicsTierSubsystem>() : nullptr;

	// Pedestrians live close to the player: one tile around the view is plenty at walking speed.
	const FIntPoint Centre = Roads->TileAt(View);
	TArray<FIntPoint> Wanted;
	for (int32 DY = -1; DY <= 1; ++DY)
	{
		for (int32 DX = -1; DX <= 1; ++DX)
		{
			Wanted.Add(FIntPoint(Centre.X + DX, Centre.Y + DY));
		}
	}
	std::vector<int> Demand;
	for (const FIntPoint& Tile : Wanted)
	{
		const FDabdabaRoadTile& RoadTile = Roads->GetTile(Tile);
		dabdaba::rules::FDensityInput Input;
		Input.BasePerTile = Settings.PedestriansPerTile;
		Input.HourFactor = HourFactor;
		Input.WeatherFactor = RainFactor;
		Input.CapacityFactor = FMath::Clamp(RoadTile.TotalFootpathLengthCm / ReferenceFootpathLengthCm, 0.f, 2.f);
		if (Zones)
		{
			const float Size = Roads->GetTileSizeCm();
			if (const FDabdabaTrafficZoneRow* Row = Zones->GetTrafficRow(Zones->GetZoneAt(FVector((Tile.X + 0.5f) * Size, (Tile.Y + 0.5f) * Size, 0.f))))
			{
				Input.ZoneFactor = Row->PedestrianFactor;
			}
		}
		Demand.push_back(FMath::Min(dabdaba::rules::TileAgentCount(Input), Settings.MaxAgentsPerTile));
	}
	const std::vector<int> Counts = dabdaba::rules::ApplyDeviceCap(Demand, Tier ? Tier->GetMaxNpcs() : 30);

	TArray<FIntPoint> Stale;
	for (const TPair<FIntPoint, FActiveTile>& Pair : ActiveTiles)
	{
		if (!Wanted.Contains(Pair.Key))
		{
			Stale.Add(Pair.Key);
		}
	}
	for (const FIntPoint& Tile : Stale)
	{
		PopulateTile(Tile, 0, 0);
		ActiveTiles.Remove(Tile);
	}
	for (int32 Index = 0; Index < Wanted.Num(); ++Index)
	{
		const int32 Count = Counts[static_cast<size_t>(Index)];
		FActiveTile* Active = ActiveTiles.Find(Wanted[Index]);
		if (!Active)
		{
			PopulateTile(Wanted[Index], Epoch, Count);
			ActiveTiles.Add(Wanted[Index], {Epoch, Count});
		}
		else if ((Active->Epoch != Epoch || Active->Count != Count) && Wanted[Index] != Centre)
		{
			PopulateTile(Wanted[Index], Epoch, Count);
			*Active = {Epoch, Count};
		}
	}
}

#if DABDABA_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GDabdabaCrowdEnableCommand(
	TEXT("Dabdaba.Crowd.Enable"),
	TEXT("Dabdaba.Crowd.Enable <0|1>: turns ambient pedestrians on this phone off or on."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (UDabdabaCrowdSubsystem* Crowd = World ? World->GetSubsystem<UDabdabaCrowdSubsystem>() : nullptr)
		{
			Crowd->SetEnabled(Args.Num() == 0 || FCString::Atoi(*Args[0]) != 0);
			UE_LOG(LogDabdabaCrowd, Display, TEXT("Crowd: %d pedestrians, game hour %d, raining %d"), Crowd->GetPedestrianCount(), Crowd->GetGameHour(), Crowd->IsRaining() ? 1 : 0);
		}
	}));
#endif
