// Copyright DABDABA. All rights reserved.

#include "Look/DabdabaFarCrowd.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Core/DabdabaContentSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Look/DabdabaLookSubsystem.h"
#include "MassEntityManager.h"
#include "MassEntityQuery.h"
#include "MassEntitySubsystem.h"
#include "MassExecutionContext.h"
#include "Platform/DabdabaGraphicsTierSubsystem.h"
#include "Rules/LookRules.h"
#include "World/DabdabaCrowdSubsystem.h"
#include "World/DabdabaRoadGraphSubsystem.h"
#include "World/DabdabaTrafficTypes.h"
#include "World/DabdabaWorldTypes.h"

namespace DabdabaFarCrowdPrivate
{
	constexpr float RangeCm = 40000.f;
	constexpr float TileSeconds = 2.f;
	/** Ten steps a second look smooth from 60 metres. */
	constexpr float DrawSeconds = 0.1f;
	/** Agents of this stream never share a seed with the near crowd's. */
	constexpr int32 FirstIndex = 100000;

	struct FPlaced
	{
		FTransform Transform;
		double DistanceSquared = 0.0;
		uint8 Kind = 0;
	};

	void Fill(UInstancedStaticMeshComponent& Mesh, const TArray<FTransform>& Wanted)
	{
		if (Mesh.GetInstanceCount() != Wanted.Num())
		{
			Mesh.ClearInstances();
			Mesh.AddInstances(Wanted, false, true);
		}
		else if (Wanted.Num() > 0)
		{
			Mesh.BatchUpdateInstancesTransforms(0, Wanted, true, true, true);
		}
	}
}

bool UDabdabaFarCrowdSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return Super::ShouldCreateSubsystem(Outer) && World && World->IsGameWorld() && !IsRunningDedicatedServer();
}

TStatId UDabdabaFarCrowdSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDabdabaFarCrowdSubsystem, STATGROUP_Tickables);
}

void UDabdabaFarCrowdSubsystem::Deinitialize()
{
	// The entity manager goes with the world and frees its entities.
	Tiles.Reset();
	Super::Deinitialize();
}

float UDabdabaFarCrowdSubsystem::WalkTo(float Start, float Speed, double ServerSeconds, float Length, bool& bOutForward)
{
	if (Length <= 1.f)
	{
		bOutForward = true;
		return 0.f;
	}
	const double There = FMath::Fmod(static_cast<double>(Start) + static_cast<double>(Speed) * ServerSeconds, 2.0 * static_cast<double>(Length));
	bOutForward = There < Length;
	return static_cast<float>(bOutForward ? There : 2.0 * static_cast<double>(Length) - There);
}

bool UDabdabaFarCrowdSubsystem::PrepareMeshes()
{
	if (bLookedForMeshes)
	{
		return Meshes.Num() > 1;
	}
	bLookedForMeshes = true;
	const UDabdabaTrafficVisualSet* Visuals = UDabdabaTrafficVisualSet::Load();
	UStaticMesh* Card = Visuals ? Visuals->CrowdCard.LoadSynchronous() : nullptr;
	if (!Card || Visuals->FarWalkerMeshes.Num() == 0)
	{
		UE_LOG(LogDabdabaLook, Log, TEXT("DA_TrafficVisuals has no far walkers or no crowd card yet, so there is no far crowd (docs/manual/M13_look.md)"));
		return false;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Holder = GetWorld()->SpawnActor<AActor>(Params);
	USceneComponent* Root = NewObject<USceneComponent>(Holder);
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	TArray<UStaticMesh*> Wanted;
	for (const TSoftObjectPtr<UStaticMesh>& Walker : Visuals->FarWalkerMeshes)
	{
		if (UStaticMesh* Mesh = Walker.LoadSynchronous())
		{
			Wanted.Add(Mesh);
		}
	}
	Wanted.Add(Card);
	for (UStaticMesh* Mesh : Wanted)
	{
		UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(Holder);
		Component->SetStaticMesh(Mesh);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetCastShadow(false);
		Component->SetupAttachment(Root);
		Component->RegisterComponent();
		Meshes.Add(Component);
	}
	return Meshes.Num() > 1;
}

void UDabdabaFarCrowdSubsystem::Tick(float DeltaTime)
{
	SecondsSinceTiles += DeltaTime;
	SecondsSinceDraw += DeltaTime;
	if (SecondsSinceDraw < DabdabaFarCrowdPrivate::DrawSeconds)
	{
		return;
	}
	SecondsSinceDraw = 0.f;
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	const UDabdabaLookSubsystem* Look = UDabdabaLookSubsystem::Get(this);
	if (!Player || !Player->PlayerCameraManager || !Look || !GetWorld()->GetSubsystem<UDabdabaRoadGraphSubsystem>() || !PrepareMeshes())
	{
		return;
	}
	const FVector View = Player->PlayerCameraManager->GetCameraLocation();
	const int32 MaxWalkers = FMath::RoundToInt32(Look->Feature(TEXT("far_crowd")));
	const int32 MaxCards = FMath::RoundToInt32(Look->Feature(TEXT("impostor_crowd")));
	if (SecondsSinceTiles >= DabdabaFarCrowdPrivate::TileSeconds)
	{
		SecondsSinceTiles = 0.f;
		UpdateTiles(View, MaxWalkers + MaxCards);
	}
	Draw(View, MaxWalkers, MaxCards);
}

void UDabdabaFarCrowdSubsystem::RemoveTile(const FIntPoint& Tile)
{
	UMassEntitySubsystem* Mass = GetWorld()->GetSubsystem<UMassEntitySubsystem>();
	TArray<FMassEntityHandle> Walkers;
	if (Tiles.RemoveAndCopyValue(Tile, Walkers) && Mass)
	{
		Mass->GetMutableEntityManager().BatchDestroyEntities(Walkers);
	}
}

void UDabdabaFarCrowdSubsystem::UpdateTiles(const FVector& View, int32 MaxWalkers)
{
	UMassEntitySubsystem* Mass = GetWorld()->GetSubsystem<UMassEntitySubsystem>();
	UDabdabaRoadGraphSubsystem* Roads = GetWorld()->GetSubsystem<UDabdabaRoadGraphSubsystem>();
	const float TileSize = Roads->GetTileSizeCm();
	if (!Mass || TileSize <= 0.f)
	{
		return;
	}
	const FIntPoint Centre = Roads->TileAt(View);
	const int32 Reach = FMath::CeilToInt32(DabdabaFarCrowdPrivate::RangeCm / TileSize);
	TSet<FIntPoint> Wanted;
	for (int32 X = -Reach; X <= Reach; ++X)
	{
		for (int32 Y = -Reach; Y <= Reach; ++Y)
		{
			Wanted.Add(Centre + FIntPoint(X, Y));
		}
	}
	TArray<FIntPoint> Old;
	Tiles.GetKeys(Old);
	for (const FIntPoint& Tile : Old)
	{
		if (!Wanted.Contains(Tile))
		{
			RemoveTile(Tile);
		}
	}

	// Streets are full in the rush hours and empty before dawn, like the near crowd.
	const UDabdabaCrowdSubsystem* Crowd = GetWorld()->GetSubsystem<UDabdabaCrowdSubsystem>();
	const UGameInstance* Game = GetWorld()->GetGameInstance();
	const UDabdabaContentSubsystem* Content = Game ? Game->GetSubsystem<UDabdabaContentSubsystem>() : nullptr;
	const float Busy = FDabdabaTrafficPopulation::HourFactor(Content ? Content->GetTable(DabdabaWorldTables::HourlyDensity) : nullptr, Crowd ? static_cast<float>(Crowd->GetGameHour()) : 12.f, true);
	const int32 PerTile = FMath::Clamp(FMath::RoundToInt32(Busy * MaxWalkers / FMath::Max(Wanted.Num(), 1)), 0, MaxWalkers);

	FMassEntityManager& Entities = Mass->GetMutableEntityManager();
	const UScriptStruct* Fragments[] = {FDabdabaFarWalkerFragment::StaticStruct()};
	const FMassArchetypeHandle Archetype = Entities.CreateArchetype(MakeArrayView(Fragments));
	const FDabdabaTrafficSettingsRow& Settings = FDabdabaWorldStatics::GetSettings(this);
	for (const FIntPoint& Tile : Wanted)
	{
		const TArray<FMassEntityHandle>* Has = Tiles.Find(Tile);
		if (Has && FMath::Abs(Has->Num() - PerTile) <= FMath::Max(2, PerTile / 4))
		{
			continue;
		}
		RemoveTile(Tile);
		const FDabdabaRoadTile& RoadTile = Roads->GetTile(Tile);
		TArray<FDabdabaFarWalkerFragment> Walkers;
		for (int32 Index = 0; Index < PerTile; ++Index)
		{
			FDabdabaTrafficAgentRef Ref;
			Ref.Tile = Tile;
			Ref.Index = DabdabaFarCrowdPrivate::FirstIndex + Index;
			Ref.bPedestrian = true;
			const uint64 Seed = FDabdabaTrafficPopulation::AgentSeed(Settings, Ref);
			FDabdabaFarWalkerFragment Walker;
			Walker.Tile = Tile;
			if (FDabdabaTrafficPopulation::PickFootpathSpawn(Seed, 0, RoadTile, Walker.Path, Walker.Start))
			{
				Walker.Speed = 100.f + static_cast<float>(Seed % 50ull);
				Walker.Kind = static_cast<uint8>((Seed >> 8) & 0xFFull);
				Walkers.Add(Walker);
			}
		}
		TArray<FMassEntityHandle>& Handles = Tiles.Add(Tile);
		if (Walkers.Num() > 0)
		{
			Entities.BatchCreateEntities(Archetype, Walkers.Num(), Handles);
			for (int32 Index = 0; Index < Handles.Num(); ++Index)
			{
				Entities.GetFragmentDataChecked<FDabdabaFarWalkerFragment>(Handles[Index]) = Walkers[Index];
			}
		}
	}
}

void UDabdabaFarCrowdSubsystem::Draw(const FVector& View, int32 MaxWalkers, int32 MaxCards)
{
	UMassEntitySubsystem* Mass = GetWorld()->GetSubsystem<UMassEntitySubsystem>();
	UDabdabaRoadGraphSubsystem* Roads = GetWorld()->GetSubsystem<UDabdabaRoadGraphSubsystem>();
	if (!Mass || !Roads)
	{
		return;
	}
	const UGameInstance* Game = GetWorld()->GetGameInstance();
	const UDabdabaGraphicsTierSubsystem* Tier = Game ? Game->GetSubsystem<UDabdabaGraphicsTierSubsystem>() : nullptr;
	const double DrawDistanceM = Tier ? Tier->GetDrawDistanceMeters() : 400.0;
	const double Now = Roads->GetServerSecondsPrecise();

	TArray<DabdabaFarCrowdPrivate::FPlaced> Walking;
	TArray<DabdabaFarCrowdPrivate::FPlaced> Cards;
	FMassEntityManager& Entities = Mass->GetMutableEntityManager();
	FMassEntityQuery Query(Entities.AsShared());
	Query.AddRequirement<FDabdabaFarWalkerFragment>(EMassFragmentAccess::ReadOnly);
	FMassExecutionContext Context = Entities.CreateExecutionContext(DabdabaFarCrowdPrivate::DrawSeconds);
	Query.ForEachEntityChunk(Context, [&](FMassExecutionContext& Chunk)
	{
		for (const FDabdabaFarWalkerFragment& Walker : Chunk.GetFragmentView<FDabdabaFarWalkerFragment>())
		{
			const FDabdabaRoadTile& RoadTile = Roads->GetTile(Walker.Tile);
			if (!RoadTile.Footpaths.IsValidIndex(Walker.Path))
			{
				continue;
			}
			const FDabdabaPolyline& Line = RoadTile.Footpaths[Walker.Path].Line;
			bool bForward = true;
			FVector Place;
			FVector Direction;
			Line.Sample(WalkTo(Walker.Start, Walker.Speed, Now, Line.Length(), bForward), Place, Direction);
			const double Distance = FVector::Dist2D(Place, View);
			const dabdaba::rules::ECrowdRing Ring = dabdaba::rules::CrowdRing(Distance / 100.0, DrawDistanceM);
			if (Ring != dabdaba::rules::ECrowdRing::Far && Ring != dabdaba::rules::ECrowdRing::Card)
			{
				continue;
			}
			DabdabaFarCrowdPrivate::FPlaced Person;
			// Cards turn to the camera.
			Person.Transform = FTransform(Ring == dabdaba::rules::ECrowdRing::Far ? (bForward ? Direction : -Direction).Rotation() : (View - Place).GetSafeNormal2D().Rotation(), Place);
			Person.DistanceSquared = Distance * Distance;
			Person.Kind = Walker.Kind;
			(Ring == dabdaba::rules::ECrowdRing::Far ? Walking : Cards).Add(Person);
		}
	});

	const auto NearestFirst = [](const DabdabaFarCrowdPrivate::FPlaced& A, const DabdabaFarCrowdPrivate::FPlaced& B) { return A.DistanceSquared < B.DistanceSquared; };
	Walking.Sort(NearestFirst);
	Cards.Sort(NearestFirst);
	const int32 Kinds = Meshes.Num() - 1;
	TArray<TArray<FTransform>> Wanted;
	Wanted.SetNum(Meshes.Num());
	for (int32 Index = 0; Index < FMath::Min(Walking.Num(), MaxWalkers); ++Index)
	{
		Wanted[Walking[Index].Kind % Kinds].Add(Walking[Index].Transform);
	}
	for (int32 Index = 0; Index < FMath::Min(Cards.Num(), MaxCards); ++Index)
	{
		Wanted.Last().Add(Cards[Index].Transform);
	}
	for (int32 Index = 0; Index < Meshes.Num(); ++Index)
	{
		DabdabaFarCrowdPrivate::Fill(*Meshes[Index], Wanted[Index]);
	}
}
