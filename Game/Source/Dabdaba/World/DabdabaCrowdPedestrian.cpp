// Copyright DABDABA. All rights reserved.

#include "World/DabdabaCrowdPedestrian.h"

#include "Animation/AnimInstance.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StateTreeComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Look/DabdabaCharacterLookComponent.h"
#include "Look/DabdabaLookSubsystem.h"
#include "Look/DabdabaSharedAnimation.h"
#include "Net/UnrealNetwork.h"
#include "Rules/TrafficRules.h"
#include "StateTree.h"
#include "World/DabdabaCrowdSubsystem.h"
#include "World/DabdabaRoadGraphSubsystem.h"
#include "World/DabdabaTrafficSubsystem.h"

ADabdabaCrowdPedestrian::ADabdabaCrowdPedestrian()
{
	PrimaryActorTick.bCanEverTick = true;
	// Ambient pedestrians are local; the server turns replication on only for promoted ones.
	bReplicates = false;
	SetReplicatingMovement(true);

	Capsule = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
	Capsule->InitCapsuleSize(30.f, 88.f);
	Capsule->SetCollisionProfileName(TEXT("Pawn"));
	RootComponent = Capsule;

	Mesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Capsule);
	Mesh->SetRelativeLocation(FVector(0.0, 0.0, -88.0));
	Mesh->SetRelativeRotation(FRotator(0.0, -90.0, 0.0));
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;

	StateTree = CreateDefaultSubobject<UStateTreeComponent>(TEXT("StateTree"));
	StateTree->SetStartLogicAutomatically(false);
}

void ADabdabaCrowdPedestrian::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADabdabaCrowdPedestrian, PromotedFrom);
	DOREPLIFETIME(ADabdabaCrowdPedestrian, KnockImpulse);
	DOREPLIFETIME(ADabdabaCrowdPedestrian, bKnockedDown);
}

void ADabdabaCrowdPedestrian::BeginPlay()
{
	Super::BeginPlay();
	if (!IsInUse() && !PromotedFrom.IsValid())
	{
		SetActorHiddenInGame(true);
		SetActorEnableCollision(false);
		SetActorTickEnabled(false);
	}
}

void ADabdabaCrowdPedestrian::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	FDabdabaSharedAnimation::Leave(*this);
	if (PromotedFrom.IsValid() && GetNetMode() != NM_DedicatedServer)
	{
		if (UDabdabaCrowdSubsystem* Crowd = GetWorld()->GetSubsystem<UDabdabaCrowdSubsystem>())
		{
			Crowd->SetAgentSuppressed(PromotedFrom, false);
		}
	}
	Super::EndPlay(EndPlayReason);
}

void ADabdabaCrowdPedestrian::ApplyAppearance(bool bStartBrain)
{
	dabdaba::rules::FTrafficRng Rng(Seed ^ 0xA77Eull);
	bUmbrella = Rng.NextUnit() < 0.5;
	WalkSpeed = static_cast<float>(Rng.NextRange(110.0, 150.0)) * (Routine == EDabdabaCrowdRoutine::Elder ? 0.7f : 1.f);
	if (const UDabdabaTrafficVisualSet* Visuals = UDabdabaTrafficVisualSet::Load())
	{
		if (Visuals->PedestrianMeshes.Num() > 0)
		{
			if (USkeletalMesh* Skeletal = Visuals->PedestrianMeshes[Rng.NextIndex(Visuals->PedestrianMeshes.Num())].LoadSynchronous())
			{
				FDabdabaSharedAnimation::Leave(*this);
				Mesh->SetSkeletalMesh(Skeletal);
			}
		}
		// Only this phone's own walkers share poses. A promoted one can be hit and fall, so it moves by itself.
		if (!bStartBrain || !FDabdabaSharedAnimation::Join(*this, *Mesh))
		{
			if (UClass* AnimClass = Visuals->PedestrianAnimClass.LoadSynchronous())
			{
				Mesh->SetAnimInstanceClass(AnimClass);
			}
		}
		if (UStateTree* Tree = bStartBrain ? Visuals->PedestrianStateTree.LoadSynchronous() : nullptr)
		{
			StateTree->SetStateTree(Tree);
			StateTree->StartLogic();
			bStateTreeRunning = true;
		}
	}
	if (const UDabdabaLookSubsystem* Look = GetNetMode() != NM_DedicatedServer ? UDabdabaLookSubsystem::Get(this) : nullptr)
	{
		Mesh->OverrideMinLOD(FMath::RoundToInt32(Look->Feature(TEXT("npc_min_lod"))));
		UDabdabaCharacterLookComponent::ApplyTone(*Mesh, UDabdabaCharacterLookComponent::PickCrowdTone(this, static_cast<float>(Rng.NextUnit())));
	}
}

void ADabdabaCrowdPedestrian::InitAgent(const FDabdabaTrafficAgentRef& InRef, uint64 InSeed, FIntPoint InTile, int32 InPath, float InDistance)
{
	AgentRef = InRef;
	Seed = InSeed;
	Routine = FDabdabaTrafficPopulation::PickRoutine(Seed);
	PathTile = InTile;
	PathIndex = InPath;
	PathDistance = InDistance;
	PathDirection = (Seed & 1ull) ? 1.f : -1.f;
	PathChanges = 0;
	ThreatSeconds = 0.f;
	RoutineCheckSeconds = 0.f;
	if (UDabdabaRoadGraphSubsystem* Roads = GetWorld()->GetSubsystem<UDabdabaRoadGraphSubsystem>())
	{
		const FDabdabaRoadTile& Tile = Roads->GetTile(PathTile);
		if (Tile.Footpaths.IsValidIndex(PathIndex))
		{
			FVector Position;
			FVector Direction;
			Tile.Footpaths[PathIndex].Line.Sample(PathDistance, Position, Direction);
			SetActorLocationAndRotation(Position + FVector(0.0, 0.0, 88.0), (Direction * PathDirection).Rotation());
		}
	}
	ApplyAppearance(true);
	SetActorHiddenInGame(false);
	SetActorEnableCollision(true);
	SetActorTickEnabled(true);
	if (!bStateTreeRunning)
	{
		BeginActivity(UDabdabaCrowdSubsystem::ActivityFor(Routine, GetWorld()->GetSubsystem<UDabdabaCrowdSubsystem>() ? GetWorld()->GetSubsystem<UDabdabaCrowdSubsystem>()->GetGameHour() : 12, false, bUmbrella));
	}
}

void ADabdabaCrowdPedestrian::ReleaseAgent()
{
	AgentRef = FDabdabaTrafficAgentRef();
	FDabdabaSharedAnimation::Leave(*this);
	if (bStateTreeRunning)
	{
		StateTree->StopLogic(TEXT("Released"));
		bStateTreeRunning = false;
	}
	bMoving = false;
	SetActorHiddenInGame(true);
	SetActorEnableCollision(false);
	SetActorTickEnabled(false);
}

void ADabdabaCrowdPedestrian::SetPromotedFrom(const FDabdabaTrafficAgentRef& Ref)
{
	PromotedFrom = Ref;
	AgentRef = Ref;
	Seed = FDabdabaTrafficPopulation::AgentSeed(FDabdabaWorldStatics::GetSettings(this), Ref);
	Routine = FDabdabaTrafficPopulation::PickRoutine(Seed);
	ApplyAppearance(false);
	Goal = GetActorLocation();
	SetActorHiddenInGame(false);
	SetActorEnableCollision(true);
	SetActorTickEnabled(true);
	ForceNetUpdate();
}

void ADabdabaCrowdPedestrian::OnRep_PromotedFrom()
{
	// The networked twin arrived: hide this phone's local copy of the same NPC.
	if (UDabdabaCrowdSubsystem* Crowd = GetWorld()->GetSubsystem<UDabdabaCrowdSubsystem>())
	{
		Crowd->SetAgentSuppressed(PromotedFrom, true);
	}
	// Same look as the local copy it replaces: appearance comes from the shared seed.
	Seed = FDabdabaTrafficPopulation::AgentSeed(FDabdabaWorldStatics::GetSettings(this), PromotedFrom);
	Routine = FDabdabaTrafficPopulation::PickRoutine(Seed);
	ApplyAppearance(false);
	SetActorHiddenInGame(false);
	SetActorEnableCollision(true);
}

void ADabdabaCrowdPedestrian::KnockDown(const FVector& Impulse)
{
	if (HasAuthority() && !bKnockedDown)
	{
		KnockImpulse = Impulse;
		bKnockedDown = true;
		OnRep_KnockedDown();
		ForceNetUpdate();
	}
}

void ADabdabaCrowdPedestrian::OnRep_KnockedDown()
{
	if (!bKnockedDown)
	{
		return;
	}
	StopMoving();
	FDabdabaSharedAnimation::Leave(*this);
	Capsule->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	SetActorTickEnabled(false);
	if (GetNetMode() != NM_DedicatedServer && Mesh->GetSkeletalMeshAsset() && Mesh->GetPhysicsAsset())
	{
		Mesh->SetCollisionProfileName(TEXT("Ragdoll"));
		Mesh->SetSimulatePhysics(true);
		Mesh->AddImpulse(KnockImpulse, NAME_None, true);
	}
}

void ADabdabaCrowdPedestrian::BeginActivity(EDabdabaCrowdActivity NewActivity)
{
	Activity = NewActivity;
	UDabdabaCrowdSubsystem* Crowd = GetWorld()->GetSubsystem<UDabdabaCrowdSubsystem>();
	if (NewActivity == EDabdabaCrowdActivity::Flee)
	{
		Goal = GetActorLocation() + (GetActorLocation() - ThreatSource).GetSafeNormal2D() * 800.0;
	}
	else
	{
		Goal = Crowd ? Crowd->ChooseGoal(*this, NewActivity, Seed) : GetActorLocation();
	}
	bMoving = !HasArrived();
}

void ADabdabaCrowdPedestrian::StopMoving()
{
	bMoving = false;
	CurrentSpeed = 0.f;
}

bool ADabdabaCrowdPedestrian::HasArrived() const
{
	return FVector::DistSquared2D(GetActorLocation(), Goal) < 300.0 * 300.0;
}

void ADabdabaCrowdPedestrian::NotifyThreat(const FVector& Source, float Seconds)
{
	ThreatSource = Source;
	ThreatSeconds = FMath::Max(ThreatSeconds, Seconds);
	if (!bStateTreeRunning)
	{
		BeginActivity(EDabdabaCrowdActivity::Flee);
	}
}

void ADabdabaCrowdPedestrian::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ThreatSeconds = FMath::Max(0.f, ThreatSeconds - DeltaSeconds);
	if (!bStateTreeRunning && !PromotedFrom.IsValid())
	{
		BuiltInRoutineTick(DeltaSeconds);
	}
	if (bMoving)
	{
		MoveAlongPaths(DeltaSeconds);
	}
	else
	{
		CurrentSpeed = FMath::FInterpTo(CurrentSpeed, 0.f, DeltaSeconds, 4.f);
	}
}

void ADabdabaCrowdPedestrian::BuiltInRoutineTick(float DeltaSeconds)
{
	RoutineCheckSeconds -= DeltaSeconds;
	if (RoutineCheckSeconds > 0.f)
	{
		return;
	}
	// Re-plan every few seconds, staggered by seed so a crowd does not turn around in unison.
	RoutineCheckSeconds = 3.f + static_cast<float>(Seed % 1000ull) / 500.f;
	const UDabdabaCrowdSubsystem* Crowd = GetWorld()->GetSubsystem<UDabdabaCrowdSubsystem>();
	if (!Crowd || ThreatSeconds > 0.f)
	{
		return;
	}
	const EDabdabaCrowdActivity Wanted = UDabdabaCrowdSubsystem::ActivityFor(Routine, Crowd->GetGameHour(), Crowd->IsRaining(), bUmbrella);
	if (Wanted != Activity || (HasArrived() && (Wanted == EDabdabaCrowdActivity::Wander || Wanted == EDabdabaCrowdActivity::Exercise)))
	{
		BeginActivity(Wanted);
	}
	else if (HasArrived())
	{
		StopMoving();
	}
}

void ADabdabaCrowdPedestrian::ChooseNextPath()
{
	UDabdabaRoadGraphSubsystem* Roads = GetWorld()->GetSubsystem<UDabdabaRoadGraphSubsystem>();
	UDabdabaCrowdSubsystem* Crowd = GetWorld()->GetSubsystem<UDabdabaCrowdSubsystem>();
	const FVector Here = GetActorLocation();
	// Footpaths whose end touches this point (within 3 m), in this tile and its neighbours; pick the one heading
	// most towards the goal. A dead end turns the pedestrian around.
	double BestScore = -2.0;
	FIntPoint BestTile = PathTile;
	int32 BestPath = INDEX_NONE;
	float BestDistance = 0.f;
	float BestDirection = -PathDirection;
	const FVector ToGoal = (Goal - Here).GetSafeNormal2D();
	const FIntPoint Centre = Roads->TileAt(Here);
	for (int32 DY = -1; DY <= 1; ++DY)
	{
		for (int32 DX = -1; DX <= 1; ++DX)
		{
			const FIntPoint Coord(Centre.X + DX, Centre.Y + DY);
			const FDabdabaRoadTile& Tile = Roads->GetTile(Coord);
			for (int32 Index = 0; Index < Tile.Footpaths.Num(); ++Index)
			{
				if (Coord == PathTile && Index == PathIndex)
				{
					continue;
				}
				const FDabdabaPolyline& Line = Tile.Footpaths[Index].Line;
				for (int32 End = 0; End < 2; ++End)
				{
					const FVector EndPoint = End == 0 ? Line.Points[0] : Line.Points.Last();
					if (FVector::DistSquared2D(EndPoint, Here) > 300.0 * 300.0)
					{
						continue;
					}
					const FVector Away = End == 0 ? (Line.Points[1] - Line.Points[0]) : (Line.Points[Line.Points.Num() - 2] - Line.Points.Last());
					const double Score = FVector::DotProduct(Away.GetSafeNormal2D(), ToGoal);
					if (Score > BestScore)
					{
						BestScore = Score;
						BestTile = Coord;
						BestPath = Index;
						BestDistance = End == 0 ? 0.f : Line.Length();
						BestDirection = End == 0 ? 1.f : -1.f;
					}
				}
			}
		}
	}
	if (BestPath == INDEX_NONE)
	{
		PathDirection = -PathDirection;
		return;
	}
	if (Crowd && !Crowd->IsCrossingOpen(BestTile, BestPath) && ThreatSeconds <= 0.f)
	{
		// Wait at the kerb for the walk phase.
		CurrentSpeed = 0.f;
		return;
	}
	PathTile = BestTile;
	PathIndex = BestPath;
	PathDistance = BestDistance;
	PathDirection = BestDirection;
	++PathChanges;
}

void ADabdabaCrowdPedestrian::MoveAlongPaths(float DeltaSeconds)
{
	UDabdabaRoadGraphSubsystem* Roads = GetWorld()->GetSubsystem<UDabdabaRoadGraphSubsystem>();
	if (!Roads)
	{
		return;
	}
	const FDabdabaRoadTile& Tile = Roads->GetTile(PathTile);
	if (!Tile.Footpaths.IsValidIndex(PathIndex))
	{
		// Promoted or off the graph: walk straight towards the goal.
		const FVector Step = (Goal - GetActorLocation()).GetSafeNormal2D() * WalkSpeed * DeltaSeconds;
		AddActorWorldOffset(Step, true);
		CurrentSpeed = WalkSpeed;
		bMoving = !HasArrived();
		return;
	}
	const FDabdabaPolyline& Line = Tile.Footpaths[PathIndex].Line;
	const float Speed = ThreatSeconds > 0.f ? WalkSpeed * 2.5f : WalkSpeed;
	CurrentSpeed = FMath::FInterpTo(CurrentSpeed, Speed, DeltaSeconds, 3.f);
	PathDistance += PathDirection * CurrentSpeed * DeltaSeconds;
	if (PathDistance < 0.f || PathDistance > Line.Length())
	{
		PathDistance = FMath::Clamp(PathDistance, 0.f, Line.Length());
		ChooseNextPath();
	}
	FVector Position;
	FVector Direction;
	const FDabdabaRoadTile& NowTile = Roads->GetTile(PathTile);
	if (NowTile.Footpaths.IsValidIndex(PathIndex))
	{
		NowTile.Footpaths[PathIndex].Line.Sample(PathDistance, Position, Direction);
		// Keep to one side of the footpath by seed so people do not walk in single file.
		const float Side = (static_cast<float>((Seed >> 8) % 100ull) / 100.f - 0.5f) * NowTile.Footpaths[PathIndex].WidthM * 60.f;
		Position += FVector::CrossProduct(FVector::UpVector, Direction) * Side;
		SetActorLocationAndRotation(Position + FVector(0.0, 0.0, 88.0), FMath::RInterpTo(GetActorRotation(), (Direction * PathDirection).Rotation(), DeltaSeconds, 6.f));
	}
	if (HasArrived())
	{
		bMoving = false;
	}
}
