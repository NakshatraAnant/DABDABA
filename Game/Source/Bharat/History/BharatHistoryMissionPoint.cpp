// Copyright [Working title]. All rights reserved.

#include "History/BharatHistoryMissionPoint.h"

#include "Components/SphereComponent.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

ABharatHistoryMissionPoint::ABharatHistoryMissionPoint()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	PrimaryActorTick.bCanEverTick = false;

	Area = CreateDefaultSubobject<USphereComponent>(TEXT("Area"));
	Area->SetSphereRadius(Radius);
	Area->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Area->SetHiddenInGame(true);
	SetRootComponent(Area);
}

void ABharatHistoryMissionPoint::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABharatHistoryMissionPoint, bConsumed);
}

bool ABharatHistoryMissionPoint::Contains(const FVector& Location) const
{
	return FVector::DistSquared(Location, GetActorLocation()) <= FMath::Square(Radius);
}

void ABharatHistoryMissionPoint::SetConsumed(bool bInConsumed)
{
	if (HasAuthority() && bConsumed != bInConsumed)
	{
		bConsumed = bInConsumed;
		OnRep_Consumed();
	}
}

void ABharatHistoryMissionPoint::OnRep_Consumed()
{
	// Only gathered items disappear; the point itself stays so a checkpoint restart can bring the item back.
	if (Kind == EBharatHistoryPointKind::GatherItem)
	{
		TArray<AActor*> AttachedActors;
		GetAttachedActors(AttachedActors);
		for (AActor* Attached : AttachedActors)
		{
			Attached->SetActorHiddenInGame(bConsumed);
		}
	}
}

ABharatHistoryMissionPoint* ABharatHistoryMissionPoint::Find(const UWorld* World, FName InPointId)
{
	if (!World || InPointId.IsNone())
	{
		return nullptr;
	}
	for (TActorIterator<ABharatHistoryMissionPoint> It(World); It; ++It)
	{
		if (It->PointId == InPointId)
		{
			return *It;
		}
	}
	return nullptr;
}
