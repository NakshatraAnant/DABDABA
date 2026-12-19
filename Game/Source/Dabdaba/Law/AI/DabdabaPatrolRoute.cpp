// Copyright DABDABA. All rights reserved.

#include "Law/AI/DabdabaPatrolRoute.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Law/AI/DabdabaPoliceDispatchSubsystem.h"

ADabdabaPatrolRoute::ADabdabaPatrolRoute()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ADabdabaPatrolRoute::BeginPlay()
{
	Super::BeginPlay();
	if (UDabdabaPoliceDispatchSubsystem* Dispatch = GetWorld()->GetSubsystem<UDabdabaPoliceDispatchSubsystem>())
	{
		Dispatch->RegisterRoute(this);
	}
}

void ADabdabaPatrolRoute::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UDabdabaPoliceDispatchSubsystem* Dispatch = GetWorld() ? GetWorld()->GetSubsystem<UDabdabaPoliceDispatchSubsystem>() : nullptr)
	{
		Dispatch->UnregisterRoute(this);
	}
	Super::EndPlay(EndPlayReason);
}

FVector ADabdabaPatrolRoute::GetPoint(int32 Index) const
{
	return Points.IsValidIndex(Index) ? GetActorTransform().TransformPosition(Points[Index]) : GetActorLocation();
}

ADabdabaRoadblock::ADabdabaRoadblock()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	Barrier = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Barrier"));
	Barrier->SetCollisionProfileName(TEXT("BlockAll"));
	// Officers and suspects on foot can look over and around it; it stops vehicles.
	Barrier->SetCanEverAffectNavigation(false);
	RootComponent = Barrier;
}
