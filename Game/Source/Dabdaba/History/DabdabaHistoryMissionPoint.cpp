// Copyright DABDABA. All rights reserved.

#include "History/DabdabaHistoryMissionPoint.h"

#include "Components/SphereComponent.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

ADabdabaHistoryMissionPoint::ADabdabaHistoryMissionPoint()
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

void ADabdabaHistoryMissionPoint::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADabdabaHistoryMissionPoint, bConsumed);
}

bool ADabdabaHistoryMissionPoint::Contains(const FVector& Location) const
{
	return FVector::DistSquared(Location, GetActorLocation()) <= FMath::Square(Radius);
}

void ADabdabaHistoryMissionPoint::SetConsumed(bool bInConsumed)
{
	if (HasAuthority() && bConsumed != bInConsumed)
	{
		bConsumed = bInConsumed;
		OnRep_Consumed();
	}
}

void ADabdabaHistoryMissionPoint::OnRep_Consumed()
{
	// Only gathered items disappear; the point itself stays so a checkpoint restart can bring the item back.
	if (Kind == EDabdabaHistoryPointKind::GatherItem)
	{
		TArray<AActor*> AttachedActors;
		GetAttachedActors(AttachedActors);
		for (AActor* Attached : AttachedActors)
		{
			Attached->SetActorHiddenInGame(bConsumed);
		}
	}
}

ADabdabaHistoryMissionPoint* ADabdabaHistoryMissionPoint::Find(const UWorld* World, FName InPointId)
{
	if (!World || InPointId.IsNone())
	{
		return nullptr;
	}
	for (TActorIterator<ADabdabaHistoryMissionPoint> It(World); It; ++It)
	{
		if (It->PointId == InPointId)
		{
			return *It;
		}
	}
	return nullptr;
}
