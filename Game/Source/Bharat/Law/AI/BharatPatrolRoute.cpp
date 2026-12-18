// Copyright [Working title]. All rights reserved.

#include "Law/AI/BharatPatrolRoute.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Law/AI/BharatPoliceDispatchSubsystem.h"

ABharatPatrolRoute::ABharatPatrolRoute()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ABharatPatrolRoute::BeginPlay()
{
	Super::BeginPlay();
	if (UBharatPoliceDispatchSubsystem* Dispatch = GetWorld()->GetSubsystem<UBharatPoliceDispatchSubsystem>())
	{
		Dispatch->RegisterRoute(this);
	}
}

void ABharatPatrolRoute::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UBharatPoliceDispatchSubsystem* Dispatch = GetWorld() ? GetWorld()->GetSubsystem<UBharatPoliceDispatchSubsystem>() : nullptr)
	{
		Dispatch->UnregisterRoute(this);
	}
	Super::EndPlay(EndPlayReason);
}

FVector ABharatPatrolRoute::GetPoint(int32 Index) const
{
	return Points.IsValidIndex(Index) ? GetActorTransform().TransformPosition(Points[Index]) : GetActorLocation();
}

ABharatRoadblock::ABharatRoadblock()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	Barrier = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Barrier"));
	Barrier->SetCollisionProfileName(TEXT("BlockAll"));
	// Officers and suspects on foot can look over and around it; it stops vehicles.
	Barrier->SetCanEverAffectNavigation(false);
	RootComponent = Barrier;
}
