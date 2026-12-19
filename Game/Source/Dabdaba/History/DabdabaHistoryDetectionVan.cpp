// Copyright DABDABA. All rights reserved.

#include "History/DabdabaHistoryDetectionVan.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "History/DabdabaHistoryRulesBridge.h"
#include "NavigationSystem.h"

ADabdabaHistoryDetectionVan::ADabdabaHistoryDetectionVan()
{
	bReplicates = true;
	SetReplicatingMovement(true);
	PrimaryActorTick.bCanEverTick = false;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetMobility(EComponentMobility::Movable);
	SetRootComponent(Mesh);
}

void ADabdabaHistoryDetectionVan::BeginPlay()
{
	Super::BeginPlay();
	StartTransform = GetActorTransform();
}

void ADabdabaHistoryDetectionVan::DriveTowards(const dabdaba::rules::history::FDirectionFindingConfig& Config, const dabdaba::rules::history::FVec2& TargetMetres, float DeltaSeconds)
{
	const FVector From = GetActorLocation();
	const dabdaba::rules::history::FVec2 Next = dabdaba::rules::history::MoveVanTowards(Config, DabdabaHistoryBridge::ToMetres2D(From), TargetMetres, DeltaSeconds);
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

void ADabdabaHistoryDetectionVan::ResetToStart()
{
	SetActorTransform(StartTransform);
}
