// Copyright DABDABA. All rights reserved.

#include "World/DabdabaTrafficSubsystem.h"

#include "Core/DabdabaContentSubsystem.h"
#include "Core/DabdabaTimeSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Platform/DabdabaGraphicsTierSubsystem.h"
#include "Rules/TrafficRules.h"
#include "World/DabdabaNpcPromotion.h"
#include "World/DabdabaRoadGraphSubsystem.h"
#include "World/DabdabaTrafficVehicleActor.h"
#include "World/DabdabaWeatherSubsystem.h"
#include "World/DabdabaZoneSubsystem.h"

namespace
{
	const UDataTable* GetWorldTable(const UWorld* World, FName TableId)
	{
		const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		const UDabdabaContentSubsystem* Content = GameInstance ? GameInstance->GetSubsystem<UDabdabaContentSubsystem>() : nullptr;
		return Content ? Content->GetTable(TableId) : nullptr;
	}

	/** Typical lane length of a city tile; tiles with more road get proportionally more cars. */
	constexpr float ReferenceLaneLengthCm = 150000.f;
}

bool UDabdabaTrafficSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	// Ambient traffic is local to each phone; the dedicated server never simulates it.
	const UWorld* World = Cast<UWorld>(Outer);
	return Super::ShouldCreateSubsystem(Outer) && World && World->GetNetMode() != NM_DedicatedServer && World->IsGameWorld();
}

void UDabdabaTrafficSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	RebuildMix();
}

void UDabdabaTrafficSubsystem::Deinitialize()
{
	for (ADabdabaTrafficVehicleActor* Actor : ActorPool)
	{
		if (IsValid(Actor))
		{
			Actor->Destroy();
		}
	}
	ActorPool.Reset();
	Agents.Reset();
	ActiveTiles.Reset();
	Super::Deinitialize();
}

TStatId UDabdabaTrafficSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDabdabaTrafficSubsystem, STATGROUP_Tickables);
}

void UDabdabaTrafficSubsystem::RebuildMix()
{
	Mix.Reset();
	TwoWheelerRows.Reset();
	if (const UDataTable* Table = GetWorldTable(GetWorld(), DabdabaWorldTables::NpcMix))
	{
		Table->ForeachRow<FDabdabaNpcVehicleMixRow>(TEXT("Mix"), [this](const FName& Row, const FDabdabaNpcVehicleMixRow& Entry)
		{
			Mix.Emplace(Row, Entry.Weight);
			if (Entry.bTwoWheeler)
			{
				TwoWheelerRows.Add(Row);
			}
		});
	}
	if (Mix.Num() == 0)
	{
		Mix.Emplace(FName(TEXT("car_hatch")), 1.f);
	}
}

void UDabdabaTrafficSubsystem::SetEnabled(bool bInEnabled)
{
	bEnabled = bInEnabled;
	if (!bEnabled)
	{
		for (FDabdabaTrafficAgent& Agent : Agents)
		{
			if (ADabdabaTrafficVehicleActor* Actor = Agent.Actor.Get())
			{
				Actor->Release();
			}
		}
		Agents.Reset();
		ActiveTiles.Reset();
	}
}

int32 UDabdabaTrafficSubsystem::GetCarCap() const
{
	const UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	const UDabdabaGraphicsTierSubsystem* Tier = GameInstance ? GameInstance->GetSubsystem<UDabdabaGraphicsTierSubsystem>() : nullptr;
	// Standard tier's figure (25 cars) when the platform layer is not up yet.
	return Tier ? Tier->GetMaxCars() : 25;
}

FVector UDabdabaTrafficSubsystem::GetViewLocation() const
{
	if (bHasViewOverride)
	{
		return ViewOverride;
	}
	if (const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
	{
		FVector Location;
		FRotator Rotation;
		PC->GetPlayerViewPoint(Location, Rotation);
		return Location;
	}
	return FVector::ZeroVector;
}

void UDabdabaTrafficSubsystem::Tick(float DeltaTime)
{
	if (!bEnabled)
	{
		return;
	}
	const FVector View = GetViewLocation();
	SecondsSinceTileUpdate += DeltaTime;
	if (SecondsSinceTileUpdate >= 1.f)
	{
		SecondsSinceTileUpdate = 0.f;
		if (const UDabdabaTimeSubsystem* Time = GetWorld()->GetSubsystem<UDabdabaTimeSubsystem>())
		{
			UpdateTiles(View, Time->GetServerUnixSeconds());
		}
		if (UDabdabaZoneSubsystem* Zones = GetWorld()->GetSubsystem<UDabdabaZoneSubsystem>())
		{
			Zones->UpdateLocalZone(View);
		}
	}
	StepSimulation(FMath::Min(DeltaTime, 0.25f));
	UpdateActors(View);
}

float UDabdabaTrafficSubsystem::DemandForTile(const FIntPoint& Tile, float GameHour, float Rain)
{
	UWorld* World = GetWorld();
	UDabdabaRoadGraphSubsystem* Roads = World->GetSubsystem<UDabdabaRoadGraphSubsystem>();
	if (!Roads)
	{
		return 0.f;
	}
	const FDabdabaRoadTile& RoadTile = Roads->GetTile(Tile);
	const FDabdabaTrafficSettingsRow& Settings = FDabdabaWorldStatics::GetSettings(this);
	dabdaba::rules::FDensityInput Input;
	Input.BasePerTile = Settings.CarsPerTile;
	Input.HourFactor = FDabdabaTrafficPopulation::HourFactor(GetWorldTable(World, DabdabaWorldTables::HourlyDensity), GameHour, false);
	Input.WeatherFactor = dabdaba::rules::RainDensityFactor(Rain, false);
	Input.CapacityFactor = FMath::Clamp(RoadTile.TotalLaneLengthCm / ReferenceLaneLengthCm, 0.f, 2.f);
	if (const UDabdabaZoneSubsystem* Zones = World->GetSubsystem<UDabdabaZoneSubsystem>())
	{
		const float Size = Roads->GetTileSizeCm();
		const FVector Centre((Tile.X + 0.5f) * Size, (Tile.Y + 0.5f) * Size, 0.f);
		if (const FDabdabaTrafficZoneRow* Row = Zones->GetTrafficRow(Zones->GetZoneAt(Centre)))
		{
			Input.ZoneFactor = Row->CarFactor;
		}
	}
	return static_cast<float>(FMath::Min(dabdaba::rules::TileAgentCount(Input), Settings.MaxAgentsPerTile));
}

void UDabdabaTrafficSubsystem::UpdateTiles(const FVector& ViewLocation, int64 ServerSeconds)
{
	UWorld* World = GetWorld();
	UDabdabaRoadGraphSubsystem* Roads = World->GetSubsystem<UDabdabaRoadGraphSubsystem>();
	if (!Roads)
	{
		return;
	}
	const FDabdabaTrafficSettingsRow& Settings = FDabdabaWorldStatics::GetSettings(this);
	const int64 Epoch = dabdaba::rules::TrafficEpoch(ServerSeconds, Settings.EpochSeconds);
	const FDabdabaGameTime GameTime = UDabdabaTimeSubsystem::ToGameTime(ServerSeconds);
	const float GameHour = GameTime.Hour + GameTime.Minute / 60.f;
	const UDabdabaWeatherSubsystem* Weather = World->GetSubsystem<UDabdabaWeatherSubsystem>();
	const float Rain = Weather ? Weather->GetRainIntensity() : 0.f;

	// Wanted tiles, nearest first (the cap favours the tiles around the player).
	const FIntPoint Centre = Roads->TileAt(ViewLocation);
	const int32 Radius = FMath::Max(Settings.ActiveRadiusTiles, 0);
	TArray<FIntPoint> Wanted;
	for (int32 DY = -Radius; DY <= Radius; ++DY)
	{
		for (int32 DX = -Radius; DX <= Radius; ++DX)
		{
			Wanted.Add(FIntPoint(Centre.X + DX, Centre.Y + DY));
		}
	}
	Wanted.Sort([&Centre](const FIntPoint& A, const FIntPoint& B) { return (A - Centre).SizeSquared() < (B - Centre).SizeSquared(); });

	std::vector<int> Demand;
	Demand.reserve(Wanted.Num());
	for (const FIntPoint& Tile : Wanted)
	{
		Demand.push_back(static_cast<int>(DemandForTile(Tile, GameHour, Rain)));
	}
	const std::vector<int> Counts = dabdaba::rules::ApplyDeviceCap(Demand, GetCarCap());

	// Drop tiles that left the area.
	TArray<FIntPoint> ToRemove;
	for (const TPair<FIntPoint, FActiveTile>& Pair : ActiveTiles)
	{
		if (!Wanted.Contains(Pair.Key))
		{
			ToRemove.Add(Pair.Key);
		}
	}
	for (const FIntPoint& Tile : ToRemove)
	{
		PopulateTile(Tile, 0, 0);
		ActiveTiles.Remove(Tile);
	}

	for (int32 Index = 0; Index < Wanted.Num(); ++Index)
	{
		const FIntPoint& Tile = Wanted[Index];
		const int32 Count = Counts[static_cast<size_t>(Index)];
		FActiveTile* Active = ActiveTiles.Find(Tile);
		const bool bNearView = FMath::Abs(Tile.X - Centre.X) <= 1 && FMath::Abs(Tile.Y - Centre.Y) <= 1;
		if (!Active)
		{
			PopulateTile(Tile, Epoch, Count);
			ActiveTiles.Add(Tile, {Epoch, Count});
		}
		else if ((Active->Epoch != Epoch || Active->Count != Count) && (!bNearView || Active->Count == 0))
		{
			// A new epoch or a new hour reshuffles only tiles the player cannot see closely, so no car pops in view.
			PopulateTile(Tile, Epoch, Count);
			Active->Epoch = Epoch;
			Active->Count = Count;
		}
	}

	// Player pawns and vehicles are obstacles NPCs yield to.
	Obstacles.Reset();
	for (TActorIterator<APawn> It(World); It; ++It)
	{
		Obstacles.Add({It->GetActorLocation(), It->GetVelocity()});
	}
}

void UDabdabaTrafficSubsystem::PopulateTile(const FIntPoint& Tile, int64 Epoch, int32 Count)
{
	for (int32 Index = Agents.Num() - 1; Index >= 0; --Index)
	{
		if (Agents[Index].Ref.Tile == Tile)
		{
			if (ADabdabaTrafficVehicleActor* Actor = Agents[Index].Actor.Get())
			{
				Actor->Release();
			}
			Agents.RemoveAtSwap(Index);
		}
	}
	if (Count <= 0)
	{
		return;
	}
	UDabdabaRoadGraphSubsystem* Roads = GetWorld()->GetSubsystem<UDabdabaRoadGraphSubsystem>();
	const FDabdabaRoadTile& RoadTile = Roads->GetTile(Tile);
	if (RoadTile.Lanes.Num() == 0)
	{
		return;
	}
	const FDabdabaTrafficSettingsRow& Settings = FDabdabaWorldStatics::GetSettings(this);
	// The first Count indices of the tile's deterministic list: a low-end phone simulates a subset of what a
	// flagship shows, never different cars.
	for (int32 Index = 0; Index < Count; ++Index)
	{
		FDabdabaTrafficAgent Agent;
		Agent.Ref.Tile = Tile;
		Agent.Ref.Epoch = Epoch;
		Agent.Ref.Index = Index;
		Agent.Seed = FDabdabaTrafficPopulation::AgentSeed(Settings, Agent.Ref);
		Agent.VehicleRow = FDabdabaTrafficPopulation::PickVehicleRow(Agent.Seed, Mix);
		Agent.bTwoWheeler = TwoWheelerRows.Contains(Agent.VehicleRow);
		Agent.LengthCm = static_cast<float>(ADabdabaTrafficVehicleActor::PlaceholderSize(Agent.VehicleRow, Agent.bTwoWheeler).X);
		Agent.bSuppressed = Suppressed.Contains(Agent.Ref);
		if (SpawnAgentOnTile(Agent, RoadTile))
		{
			Agents.Add(MoveTemp(Agent));
		}
	}
}

bool UDabdabaTrafficSubsystem::SpawnAgentOnTile(FDabdabaTrafficAgent& Agent, const FDabdabaRoadTile& Tile)
{
	int32 Lane = INDEX_NONE;
	float Distance = 0.f;
	if (!FDabdabaTrafficPopulation::PickLaneSpawn(Agent.Seed, Agent.Respawns, Tile, Lane, Distance))
	{
		return false;
	}
	const FDabdabaRoadLane& RoadLane = Tile.Lanes[Lane];
	const FDabdabaTrafficSettingsRow& Settings = FDabdabaWorldStatics::GetSettings(this);
	dabdaba::rules::FTrafficRng Rng(Agent.Seed ^ 0x5157ull);
	const float LimitKmh = RoadLane.SpeedLimitKmh > 0.f ? RoadLane.SpeedLimitKmh : Settings.DefaultCitySpeedKmh;
	// Some drivers keep under the limit, a few do not: realistic, and it gives the law cameras something to do.
	Agent.DesiredSpeedMs = LimitKmh / 3.6f * Settings.NpcDesiredSpeedFactor * static_cast<float>(Rng.NextRange(0.8, 1.15));
	Agent.LaneTile = Tile.Coord;
	Agent.LaneIndex = Lane;
	Agent.DistanceAlong = Distance;
	Agent.SpeedMs = Agent.DesiredSpeedMs * 0.5f;
	RoadLane.Line.Sample(Distance, Agent.Position, Agent.Direction);
	return true;
}

void UDabdabaTrafficSubsystem::StepSimulation(float DeltaSeconds)
{
	Accumulator += DeltaSeconds;
	UDabdabaRoadGraphSubsystem* Roads = GetWorld() ? GetWorld()->GetSubsystem<UDabdabaRoadGraphSubsystem>() : nullptr;
	if (!Roads)
	{
		return;
	}
	const double ServerSeconds = Roads->GetServerSecondsPrecise();
	while (Accumulator >= FixedStep)
	{
		Accumulator -= FixedStep;
		for (FDabdabaTrafficAgent& Agent : Agents)
		{
			StepAgent(Agent, FixedStep, ServerSeconds);
		}
	}
}

void UDabdabaTrafficSubsystem::StepAgent(FDabdabaTrafficAgent& Agent, float Dt, double ServerSeconds)
{
	UDabdabaRoadGraphSubsystem* Roads = GetWorld()->GetSubsystem<UDabdabaRoadGraphSubsystem>();
	const FDabdabaRoadTile& Tile = Roads->GetTile(Agent.LaneTile);
	if (!Tile.Lanes.IsValidIndex(Agent.LaneIndex))
	{
		return;
	}
	const FDabdabaRoadLane& Lane = Tile.Lanes[Agent.LaneIndex];
	const FDabdabaTrafficSettingsRow& Settings = FDabdabaWorldStatics::GetSettings(this);

	// Leader: the nearest car ahead on the same lane, the stop line on red, or a player in the lane.
	double GapM = 1e6;
	double LeaderSpeed = Agent.DesiredSpeedMs;
	for (const FDabdabaTrafficAgent& Other : Agents)
	{
		if (&Other != &Agent && Other.LaneTile == Agent.LaneTile && Other.LaneIndex == Agent.LaneIndex && Other.DistanceAlong > Agent.DistanceAlong && !Other.bSuppressed)
		{
			const double Gap = (Other.DistanceAlong - Agent.DistanceAlong - 0.5f * (Other.LengthCm + Agent.LengthCm)) / 100.0;
			if (Gap < GapM)
			{
				GapM = Gap;
				LeaderSpeed = Other.SpeedMs;
			}
		}
	}
	if (Lane.SignalIndex != INDEX_NONE && Lane.StopLineDistance > Agent.DistanceAlong - 50.f)
	{
		const dabdaba::rules::FSignalState Light = Roads->GetSignalState(Tile.Signals[Lane.SignalIndex], Lane.SignalGroup, ServerSeconds);
		const double ToLine = (Lane.StopLineDistance - Agent.DistanceAlong - 0.5f * Agent.LengthCm) / 100.0;
		const bool bHornPush = Agent.HornUrge > 0.f && Light.Light == dabdaba::rules::ESignalLight::Amber;
		if (!bHornPush && dabdaba::rules::ShouldStopForLight(Light.Light, ToLine, Agent.SpeedMs, Settings.AmberComfortDecelMs2) && ToLine < GapM)
		{
			GapM = FMath::Max(ToLine, 0.1);
			LeaderSpeed = 0.0;
		}
	}
	for (const FObstacle& Obstacle : Obstacles)
	{
		const FVector Offset = Obstacle.Position - Agent.Position;
		const double Ahead = FVector::DotProduct(Offset, Agent.Direction);
		const double Lateral = FVector::CrossProduct(Agent.Direction, Offset).Z;
		if (Ahead > 0.0 && Ahead < 4000.0 && FMath::Abs(Lateral) < 250.0)
		{
			const double Gap = (Ahead - 0.5 * Agent.LengthCm - 150.0) / 100.0;
			if (Gap < GapM)
			{
				GapM = Gap;
				LeaderSpeed = FMath::Max(0.0, FVector::DotProduct(Obstacle.Velocity, Agent.Direction) / 100.0);
			}
		}
	}

	// A horn behind makes the driver hurry a little and edge aside; the urge fades after a few seconds.
	float Desired = Agent.DesiredSpeedMs;
	if (Agent.HornDelay >= 0.f)
	{
		Agent.HornDelay -= Dt;
		if (Agent.HornDelay < 0.f)
		{
			Agent.HornUrge = 3.f;
		}
	}
	if (Agent.HornUrge > 0.f)
	{
		Agent.HornUrge -= Dt;
		Desired *= 1.15f;
		Agent.LateralOffsetCm = FMath::FInterpTo(Agent.LateralOffsetCm, -80.f, Dt, 2.f);
	}
	else
	{
		Agent.LateralOffsetCm = FMath::FInterpTo(Agent.LateralOffsetCm, 0.f, Dt, 1.f);
	}

	dabdaba::rules::FIdmParams Idm;
	if (Agent.bTwoWheeler)
	{
		Idm.MaxAccel = 2.2;
		Idm.MinGapM = 1.0;
		Idm.TimeHeadwayS = 0.8;
	}
	const double Accel = dabdaba::rules::IdmAcceleration(Agent.SpeedMs, Desired, GapM, LeaderSpeed, Idm);
	Agent.SpeedMs = FMath::Max(0.f, Agent.SpeedMs + static_cast<float>(Accel) * Dt);
	Agent.DistanceAlong += Agent.SpeedMs * Dt * 100.f;
	if (Agent.DistanceAlong >= Lane.Line.Length())
	{
		ContinueOntoNextLane(Agent);
	}
	const FDabdabaRoadTile& NowTile = Roads->GetTile(Agent.LaneTile);
	if (NowTile.Lanes.IsValidIndex(Agent.LaneIndex))
	{
		NowTile.Lanes[Agent.LaneIndex].Line.Sample(Agent.DistanceAlong, Agent.Position, Agent.Direction);
		const FVector Right = FVector::CrossProduct(FVector::UpVector, Agent.Direction);
		Agent.Position += Right * -Agent.LateralOffsetCm;
	}
}

void UDabdabaTrafficSubsystem::ContinueOntoNextLane(FDabdabaTrafficAgent& Agent)
{
	UDabdabaRoadGraphSubsystem* Roads = GetWorld()->GetSubsystem<UDabdabaRoadGraphSubsystem>();
	const FDabdabaRoadTile& Tile = Roads->GetTile(Agent.LaneTile);
	const FDabdabaRoadLane& Lane = Tile.Lanes[Agent.LaneIndex];
	const float LaneLength = Lane.Line.Length();
	const float Overflow = Agent.DistanceAlong - LaneLength;
	if (Lane.Next.Num() > 0)
	{
		dabdaba::rules::FTrafficRng Rng(Agent.Seed + static_cast<uint64>(Agent.LaneIndex) * 31ull + static_cast<uint64>(Agent.Respawns));
		Agent.LaneIndex = Lane.Next[Rng.NextIndex(Lane.Next.Num())];
		Agent.DistanceAlong = Overflow;
		return;
	}
	// Hand over to a lane in the next tile that starts where this one ends, if that tile is active.
	FVector End;
	FVector Direction;
	Lane.Line.Sample(LaneLength, End, Direction);
	// FindNearestLane may load tiles and evict this one from the cache: do not touch Lane after it.
	const FVector Probe = End + Direction * 150.f;
	const FDabdabaLaneHit Hit = Roads->FindNearestLane(Probe, 400.f);
	if (Hit.IsValid() && ActiveTiles.Contains(Hit.Tile) && Hit.DistanceAlong < 500.f && FVector::DotProduct(Hit.Direction, Direction) > 0.5)
	{
		Agent.LaneTile = Hit.Tile;
		Agent.LaneIndex = Hit.LaneIndex;
		Agent.DistanceAlong = Hit.DistanceAlong + Overflow;
		return;
	}
	// Dead end or leaving the simulated area: the same car reappears elsewhere in its spawn tile.
	++Agent.Respawns;
	if (!SpawnAgentOnTile(Agent, Roads->GetTile(Agent.Ref.Tile)))
	{
		Agent.DistanceAlong = LaneLength;
		Agent.SpeedMs = 0.f;
	}
}

void UDabdabaTrafficSubsystem::UpdateActors(const FVector& ViewLocation)
{
	const UGameInstance* GameInstance = GetWorld()->GetGameInstance();
	const UDabdabaGraphicsTierSubsystem* Tier = GameInstance ? GameInstance->GetSubsystem<UDabdabaGraphicsTierSubsystem>() : nullptr;
	const double DrawDistanceCm = (Tier ? Tier->GetDrawDistanceMeters() : 400.f) * 100.0;
	for (FDabdabaTrafficAgent& Agent : Agents)
	{
		const bool bVisible = !Agent.bSuppressed && FVector::DistSquared(Agent.Position, ViewLocation) < DrawDistanceCm * DrawDistanceCm;
		ADabdabaTrafficVehicleActor* Actor = Agent.Actor.Get();
		if (!bVisible)
		{
			if (Actor)
			{
				Actor->Release();
				Agent.Actor.Reset();
			}
			continue;
		}
		if (!Actor)
		{
			for (ADabdabaTrafficVehicleActor* Pooled : ActorPool)
			{
				if (IsValid(Pooled) && !Pooled->IsInUse())
				{
					Actor = Pooled;
					break;
				}
			}
			if (!Actor)
			{
				FActorSpawnParameters Params;
				Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				Params.ObjectFlags |= RF_Transient;
				Actor = GetWorld()->SpawnActor<ADabdabaTrafficVehicleActor>(ADabdabaTrafficVehicleActor::StaticClass(), FTransform(Agent.Position), Params);
				if (!Actor)
				{
					continue;
				}
				ActorPool.Add(Actor);
			}
			Actor->AssignAgent(Agent.Ref, Agent.VehicleRow, Agent.bTwoWheeler);
			Agent.Actor = Actor;
		}
		const FVector Size = ADabdabaTrafficVehicleActor::PlaceholderSize(Agent.VehicleRow, Agent.bTwoWheeler);
		Actor->SetActorLocationAndRotation(Agent.Position + FVector(0.0, 0.0, Size.Z * 0.5), Agent.Direction.Rotation(), false, nullptr, ETeleportType::TeleportPhysics);
	}
}

void UDabdabaTrafficSubsystem::NotifyHorn(const FVector& Location, const FVector& Forward)
{
	const float Radius = FDabdabaWorldStatics::GetSettings(this).HornRadiusM * 100.f;
	for (FDabdabaTrafficAgent& Agent : Agents)
	{
		const FVector Offset = Agent.Position - Location;
		if (Offset.SizeSquared() < Radius * Radius && FVector::DotProduct(Offset, Forward) > 0.0 && Agent.HornUrge <= 0.f && Agent.HornDelay < 0.f)
		{
			Agent.HornDelay = static_cast<float>(dabdaba::rules::HornReactionDelay(Agent.Seed));
		}
	}
}

void UDabdabaTrafficSubsystem::SetAgentSuppressed(const FDabdabaTrafficAgentRef& Ref, bool bInSuppressed)
{
	if (bInSuppressed)
	{
		Suppressed.Add(Ref);
	}
	else
	{
		Suppressed.Remove(Ref);
	}
	for (FDabdabaTrafficAgent& Agent : Agents)
	{
		if (Agent.Ref == Ref)
		{
			Agent.bSuppressed = bInSuppressed;
		}
	}
}

bool UDabdabaTrafficSubsystem::GetAgentTransform(const FDabdabaTrafficAgentRef& Ref, FTransform& OutTransform, FVector& OutVelocity) const
{
	for (const FDabdabaTrafficAgent& Agent : Agents)
	{
		if (Agent.Ref == Ref)
		{
			OutTransform = FTransform(Agent.Direction.Rotation(), Agent.Position);
			OutVelocity = Agent.Direction * Agent.SpeedMs * 100.f;
			return true;
		}
	}
	return false;
}

bool UDabdabaTrafficSubsystem::FindNearestAgent(const FVector& Location, float RadiusCm, FDabdabaTrafficAgentRef& OutRef, FTransform& OutTransform) const
{
	double Best = static_cast<double>(RadiusCm) * RadiusCm;
	bool bFound = false;
	for (const FDabdabaTrafficAgent& Agent : Agents)
	{
		const double DistSq = FVector::DistSquared(Agent.Position, Location);
		if (!Agent.bSuppressed && DistSq < Best)
		{
			Best = DistSq;
			OutRef = Agent.Ref;
			OutTransform = FTransform(Agent.Direction.Rotation(), Agent.Position);
			bFound = true;
		}
	}
	return bFound;
}

void UDabdabaTrafficSubsystem::RequestPromotion(const FDabdabaTrafficAgentRef& Ref, EDabdabaPromotionReason Reason)
{
	FTransform Transform;
	FVector Velocity;
	if (!GetAgentTransform(Ref, Transform, Velocity))
	{
		return;
	}
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		if (PC && PC->IsLocalController())
		{
			if (UDabdabaNpcPromotionComponent* Promotion = PC->FindComponentByClass<UDabdabaNpcPromotionComponent>())
			{
				Promotion->RequestPromotion(Ref, Reason, Transform, Velocity);
				return;
			}
		}
	}
	UE_LOG(LogDabdabaTraffic, Warning, TEXT("No promotion component on the local controller; %s stays local."), *Ref.ToString());
}

#if DABDABA_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GDabdabaTrafficToggleCommand(
	TEXT("Dabdaba.Traffic.Enable"),
	TEXT("Dabdaba.Traffic.Enable <0|1>: turns ambient traffic on this phone off or on."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (UDabdabaTrafficSubsystem* Traffic = World ? World->GetSubsystem<UDabdabaTrafficSubsystem>() : nullptr)
		{
			Traffic->SetEnabled(Args.Num() == 0 || FCString::Atoi(*Args[0]) != 0);
			UE_LOG(LogDabdabaTraffic, Display, TEXT("Traffic %s, %d agents, cap %d"), Args.Num() == 0 || FCString::Atoi(*Args[0]) != 0 ? TEXT("on") : TEXT("off"), Traffic->GetAgentCount(), Traffic->GetCarCap());
		}
	}));
#endif
