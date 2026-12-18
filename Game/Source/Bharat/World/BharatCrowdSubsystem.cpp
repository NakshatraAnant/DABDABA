// Copyright [Working title]. All rights reserved.

#include "World/BharatCrowdSubsystem.h"

#include "Core/BharatContentSubsystem.h"
#include "Core/BharatTimeSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Platform/BharatGraphicsTierSubsystem.h"
#include "Rules/TrafficRules.h"
#include "World/BharatCrowdPedestrian.h"
#include "World/BharatRoadGraphSubsystem.h"
#include "World/BharatWeatherSubsystem.h"
#include "World/BharatZoneSubsystem.h"

namespace
{
	constexpr float ReferenceFootpathLengthCm = 120000.f;
}

bool UBharatCrowdSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return Super::ShouldCreateSubsystem(Outer) && World && World->GetNetMode() != NM_DedicatedServer && World->IsGameWorld();
}

void UBharatCrowdSubsystem::Deinitialize()
{
	for (ABharatCrowdPedestrian* Pedestrian : Pool)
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

TStatId UBharatCrowdSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UBharatCrowdSubsystem, STATGROUP_Tickables);
}

EBharatCrowdActivity UBharatCrowdSubsystem::ActivityFor(EBharatCrowdRoutine Routine, int32 GameHour, bool bRaining, bool bHasUmbrella)
{
	if (bRaining && !bHasUmbrella && Routine != EBharatCrowdRoutine::Vendor)
	{
		return EBharatCrowdActivity::Shelter;
	}
	const int32 H = ((GameHour % 24) + 24) % 24;
	auto In = [H](int32 Start, int32 End) { return H >= Start && H < End; };
	switch (Routine)
	{
	case EBharatCrowdRoutine::Commuter:
		if (In(7, 10) || In(17, 21)) return EBharatCrowdActivity::Commute;
		if (In(10, 17)) return EBharatCrowdActivity::Work;
		return In(21, 24) ? EBharatCrowdActivity::Wander : EBharatCrowdActivity::Rest;
	case EBharatCrowdRoutine::Shopper:
		if (In(10, 13) || In(16, 21)) return EBharatCrowdActivity::Shop;
		return In(6, 23) ? EBharatCrowdActivity::Wander : EBharatCrowdActivity::Rest;
	case EBharatCrowdRoutine::Vendor:
		return In(8, 22) ? EBharatCrowdActivity::Work : EBharatCrowdActivity::Rest;
	case EBharatCrowdRoutine::Jogger:
		if (In(5, 8) || In(18, 20)) return EBharatCrowdActivity::Exercise;
		return In(8, 22) ? EBharatCrowdActivity::Wander : EBharatCrowdActivity::Rest;
	case EBharatCrowdRoutine::Elder:
		if (In(6, 9)) return EBharatCrowdActivity::Exercise;
		if (In(9, 18)) return EBharatCrowdActivity::Rest;
		return In(18, 21) ? EBharatCrowdActivity::Wander : EBharatCrowdActivity::Rest;
	case EBharatCrowdRoutine::Student:
		if (In(7, 9) || In(13, 15)) return EBharatCrowdActivity::Commute;
		return In(15, 22) ? EBharatCrowdActivity::Wander : EBharatCrowdActivity::Rest;
	default:
		return EBharatCrowdActivity::Wander;
	}
}

int32 UBharatCrowdSubsystem::GetGameHour() const
{
	const UBharatTimeSubsystem* Time = GetWorld() ? GetWorld()->GetSubsystem<UBharatTimeSubsystem>() : nullptr;
	return Time ? Time->GetGameTime().Hour : 12;
}

bool UBharatCrowdSubsystem::IsRaining() const
{
	const UBharatWeatherSubsystem* Weather = GetWorld() ? GetWorld()->GetSubsystem<UBharatWeatherSubsystem>() : nullptr;
	return Weather && Weather->GetRainIntensity() > 0.2f;
}

FVector UBharatCrowdSubsystem::ChooseGoal(const ABharatCrowdPedestrian& Pedestrian, EBharatCrowdActivity Activity, uint64 Seed)
{
	UBharatRoadGraphSubsystem* Roads = GetWorld()->GetSubsystem<UBharatRoadGraphSubsystem>();
	const UBharatZoneSubsystem* Zones = GetWorld()->GetSubsystem<UBharatZoneSubsystem>();
	const FVector Here = Pedestrian.GetActorLocation();
	if (!Roads || ActiveTiles.Num() == 0)
	{
		return Here;
	}
	// Rest, work and shelter keep people near where they are; the others go somewhere chosen by seed and hour.
	const bool bLocal = Activity == EBharatCrowdActivity::Rest || Activity == EBharatCrowdActivity::Work || Activity == EBharatCrowdActivity::Shelter;
	bharat::rules::FTrafficRng Rng(Seed ^ (static_cast<uint64>(GetGameHour()) << 40) ^ static_cast<uint64>(Activity));
	TArray<FIntPoint> Tiles;
	ActiveTiles.GetKeys(Tiles);
	Tiles.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });
	FVector Best = Here;
	double BestScore = -1e30;
	for (int32 Attempt = 0; Attempt < 6; ++Attempt)
	{
		const FIntPoint Tile = bLocal ? Roads->TileAt(Here) : Tiles[Rng.NextIndex(Tiles.Num())];
		const FBharatRoadTile& RoadTile = Roads->GetTile(Tile);
		int32 Path = INDEX_NONE;
		float Distance = 0.f;
		if (!FBharatTrafficPopulation::PickFootpathSpawn(Rng.NextU64(), Attempt, RoadTile, Path, Distance))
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
			const EBharatZone Zone = Zones->GetZoneAt(Point);
			if (Activity == EBharatCrowdActivity::Exercise && Zone == EBharatZone::SeaFace) Score += 1e6;
			if (Activity == EBharatCrowdActivity::Shop && Zone == EBharatZone::BazaarLanes) Score += 1e6;
			if (Activity == EBharatCrowdActivity::Commute && Zone == EBharatZone::TerminusSquare) Score += 1e6;
		}
		if (Score > BestScore)
		{
			BestScore = Score;
			Best = Point;
		}
	}
	return Best;
}

bool UBharatCrowdSubsystem::IsCrossingOpen(FIntPoint Tile, int32 FootpathIndex)
{
	UBharatRoadGraphSubsystem* Roads = GetWorld()->GetSubsystem<UBharatRoadGraphSubsystem>();
	if (!Roads)
	{
		return true;
	}
	const FBharatRoadTile& RoadTile = Roads->GetTile(Tile);
	if (!RoadTile.Footpaths.IsValidIndex(FootpathIndex))
	{
		return true;
	}
	const FBharatFootpath& Path = RoadTile.Footpaths[FootpathIndex];
	if (!Path.bCrossing || !RoadTile.Signals.IsValidIndex(Path.CrossingSignalIndex))
	{
		return true;
	}
	return Roads->GetSignalState(RoadTile.Signals[Path.CrossingSignalIndex], 0, Roads->GetServerSecondsPrecise()).bPedestrianWalk;
}

void UBharatCrowdSubsystem::NotifyDanger(const FVector& Location, float RadiusCm, float Seconds)
{
	for (ABharatCrowdPedestrian* Pedestrian : Pool)
	{
		if (IsValid(Pedestrian) && Pedestrian->IsInUse() && FVector::DistSquared(Pedestrian->GetActorLocation(), Location) < RadiusCm * RadiusCm)
		{
			Pedestrian->NotifyThreat(Location, Seconds);
		}
	}
}

int32 UBharatCrowdSubsystem::GetPedestrianCount() const
{
	int32 Count = 0;
	for (const ABharatCrowdPedestrian* Pedestrian : Pool)
	{
		Count += (IsValid(Pedestrian) && Pedestrian->IsInUse()) ? 1 : 0;
	}
	return Count;
}

void UBharatCrowdSubsystem::SetEnabled(bool bInEnabled)
{
	bEnabled = bInEnabled;
	if (!bEnabled)
	{
		for (ABharatCrowdPedestrian* Pedestrian : Pool)
		{
			if (IsValid(Pedestrian))
			{
				Pedestrian->ReleaseAgent();
			}
		}
		ActiveTiles.Reset();
	}
}

void UBharatCrowdSubsystem::SetAgentSuppressed(const FBharatTrafficAgentRef& Ref, bool bSuppressed)
{
	if (bSuppressed)
	{
		Suppressed.Add(Ref);
		for (ABharatCrowdPedestrian* Pedestrian : Pool)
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

bool UBharatCrowdSubsystem::FindNearestPedestrian(const FVector& Location, float RadiusCm, FBharatTrafficAgentRef& OutRef, FTransform& OutTransform) const
{
	double Best = static_cast<double>(RadiusCm) * RadiusCm;
	bool bFound = false;
	for (const ABharatCrowdPedestrian* Pedestrian : Pool)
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

void UBharatCrowdSubsystem::Tick(float DeltaTime)
{
	SecondsSinceUpdate += DeltaTime;
	if (bEnabled && SecondsSinceUpdate >= 1.f)
	{
		SecondsSinceUpdate = 0.f;
		UpdateTiles();
	}
}

ABharatCrowdPedestrian* UBharatCrowdSubsystem::AcquirePedestrian()
{
	for (ABharatCrowdPedestrian* Pedestrian : Pool)
	{
		if (IsValid(Pedestrian) && !Pedestrian->IsInUse())
		{
			return Pedestrian;
		}
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.ObjectFlags |= RF_Transient;
	ABharatCrowdPedestrian* Spawned = GetWorld()->SpawnActor<ABharatCrowdPedestrian>(ABharatCrowdPedestrian::StaticClass(), FTransform::Identity, Params);
	if (Spawned)
	{
		Pool.Add(Spawned);
	}
	return Spawned;
}

void UBharatCrowdSubsystem::PopulateTile(const FIntPoint& Tile, int64 Epoch, int32 Count)
{
	for (ABharatCrowdPedestrian* Pedestrian : Pool)
	{
		if (IsValid(Pedestrian) && Pedestrian->IsInUse() && Pedestrian->GetAgentRef().Tile == Tile)
		{
			Pedestrian->ReleaseAgent();
		}
	}
	UBharatRoadGraphSubsystem* Roads = GetWorld()->GetSubsystem<UBharatRoadGraphSubsystem>();
	const FBharatRoadTile& RoadTile = Roads->GetTile(Tile);
	const FBharatTrafficSettingsRow& Settings = FBharatWorldStatics::GetSettings(this);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		FBharatTrafficAgentRef Ref;
		Ref.Tile = Tile;
		Ref.Epoch = Epoch;
		Ref.Index = Index;
		Ref.bPedestrian = true;
		if (Suppressed.Contains(Ref))
		{
			continue;
		}
		const uint64 Seed = FBharatTrafficPopulation::AgentSeed(Settings, Ref);
		int32 Path = INDEX_NONE;
		float Distance = 0.f;
		if (!FBharatTrafficPopulation::PickFootpathSpawn(Seed, 0, RoadTile, Path, Distance))
		{
			return;
		}
		if (ABharatCrowdPedestrian* Pedestrian = AcquirePedestrian())
		{
			Pedestrian->InitAgent(Ref, Seed, Tile, Path, Distance);
		}
	}
}

void UBharatCrowdSubsystem::UpdateTiles()
{
	UWorld* World = GetWorld();
	UBharatRoadGraphSubsystem* Roads = World->GetSubsystem<UBharatRoadGraphSubsystem>();
	const UBharatTimeSubsystem* Time = World->GetSubsystem<UBharatTimeSubsystem>();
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
	const FBharatTrafficSettingsRow& Settings = FBharatWorldStatics::GetSettings(this);
	const int64 Now = Time->GetServerUnixSeconds();
	const int64 Epoch = bharat::rules::TrafficEpoch(Now, Settings.EpochSeconds);
	const FBharatGameTime GameTime = UBharatTimeSubsystem::ToGameTime(Now);
	const UGameInstance* GameInstance = World->GetGameInstance();
	const UBharatContentSubsystem* Content = GameInstance ? GameInstance->GetSubsystem<UBharatContentSubsystem>() : nullptr;
	const float HourFactor = FBharatTrafficPopulation::HourFactor(Content ? Content->GetTable(BharatWorldTables::HourlyDensity) : nullptr, GameTime.Hour + GameTime.Minute / 60.f, true);
	const UBharatWeatherSubsystem* Weather = World->GetSubsystem<UBharatWeatherSubsystem>();
	const double RainFactor = bharat::rules::RainDensityFactor(Weather ? Weather->GetRainIntensity() : 0.0, true);
	const UBharatZoneSubsystem* Zones = World->GetSubsystem<UBharatZoneSubsystem>();
	const UBharatGraphicsTierSubsystem* Tier = GameInstance ? GameInstance->GetSubsystem<UBharatGraphicsTierSubsystem>() : nullptr;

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
		const FBharatRoadTile& RoadTile = Roads->GetTile(Tile);
		bharat::rules::FDensityInput Input;
		Input.BasePerTile = Settings.PedestriansPerTile;
		Input.HourFactor = HourFactor;
		Input.WeatherFactor = RainFactor;
		Input.CapacityFactor = FMath::Clamp(RoadTile.TotalFootpathLengthCm / ReferenceFootpathLengthCm, 0.f, 2.f);
		if (Zones)
		{
			const float Size = Roads->GetTileSizeCm();
			if (const FBharatTrafficZoneRow* Row = Zones->GetTrafficRow(Zones->GetZoneAt(FVector((Tile.X + 0.5f) * Size, (Tile.Y + 0.5f) * Size, 0.f))))
			{
				Input.ZoneFactor = Row->PedestrianFactor;
			}
		}
		Demand.push_back(FMath::Min(bharat::rules::TileAgentCount(Input), Settings.MaxAgentsPerTile));
	}
	const std::vector<int> Counts = bharat::rules::ApplyDeviceCap(Demand, Tier ? Tier->GetMaxNpcs() : 30);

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

#if BHARAT_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GBharatCrowdEnableCommand(
	TEXT("Bharat.Crowd.Enable"),
	TEXT("Bharat.Crowd.Enable <0|1>: turns ambient pedestrians on this phone off or on."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (UBharatCrowdSubsystem* Crowd = World ? World->GetSubsystem<UBharatCrowdSubsystem>() : nullptr)
		{
			Crowd->SetEnabled(Args.Num() == 0 || FCString::Atoi(*Args[0]) != 0);
			UE_LOG(LogBharatCrowd, Display, TEXT("Crowd: %d pedestrians, game hour %d, raining %d"), Crowd->GetPedestrianCount(), Crowd->GetGameHour(), Crowd->IsRaining() ? 1 : 0);
		}
	}));
#endif
