// Copyright [Working title]. All rights reserved.

#include "History/BharatHistoryDetectionVan.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "History/BharatHistoryRulesBridge.h"
#include "NavigationSystem.h"

ABharatHistoryDetectionVan::ABharatHistoryDetectionVan()
{
	bReplicates = true;
	SetReplicatingMovement(true);
	PrimaryActorTick.bCanEverTick = false;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetMobility(EComponentMobility::Movable);
	SetRootComponent(Mesh);
}

void ABharatHistoryDetectionVan::BeginPlay()
{
	Super::BeginPlay();
	StartTransform = GetActorTransform();
}

void ABharatHistoryDetectionVan::DriveTowards(const bharat::rules::history::FDirectionFindingConfig& Config, const bharat::rules::history::FVec2& TargetMetres, float DeltaSeconds)
{
	const FVector From = GetActorLocation();
	const bharat::rules::history::FVec2 Next = bharat::rules::history::MoveVanTowards(Config, BharatHistoryBridge::ToMetres2D(From), TargetMetres, DeltaSeconds);
	FVector To(Next.X * 100.0, Next.Y * 100.0, From.Z);
	// Streets only: a step that leaves the navigation mesh is pulled back onto it, so a van never enters a building.
	if (const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
	{
		FNavLocation OnRoad;
		if (!Navigation->ProjectPointToNavigation(To, OnRoad, FVector(300.0, 300.0, 500.0)))
		{
			return;
		}
		To = OnRoad.Location;
	}
	const FVector Step = To - From;
	if (Step.SizeSquared2D() > 1.0)
	{
		SetActorLocationAndRotation(To, FRotator(0.0, Step.Rotation().Yaw, 0.0));
	}
}

void ABharatHistoryDetectionVan::ResetToStart()
{
	SetActorTransform(StartTransform);
}
