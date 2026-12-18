// Copyright [Working title]. All rights reserved.

#include "Vehicles/BharatVehicleServicePoints.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/BharatCollision.h"
#include "GameFramework/Pawn.h"

#define LOCTEXT_NAMESPACE "BharatVehicleServicePoints"

ABharatVehiclePointBase::ABharatVehiclePointBase()
{
	// Placed in the level and loaded on every machine; nothing on it changes, so it needs a net address, not updates.
	bReplicates = true;
	NetDormancy = DORM_Initial;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	RootComponent = Mesh;
	Reach = CreateDefaultSubobject<UBoxComponent>(TEXT("Reach"));
	Reach->SetupAttachment(Mesh);
	Reach->SetBoxExtent(FVector(80.0, 80.0, 110.0));
	Reach->SetCollisionProfileName(BharatCollision::InteractableProfile);
}

bool ABharatVehiclePointBase::CanInteract(APawn* User) const
{
	return IsValid(User) && FVector::DistSquared(User->GetActorLocation(), GetActorLocation()) < FMath::Square(800.0);
}

void ABharatVehiclePointBase::Interact(APawn* User)
{
	OnUsed.Broadcast(this, User);
}

FText ABharatFuelPump::GetInteractionLabel(APawn* User) const
{
	return CanInteract(User) ? LOCTEXT("Fuel", "Fill up") : FText::GetEmpty();
}

FText ABharatVehicleServicePoint::GetInteractionLabel(APawn* User) const
{
	return CanInteract(User) ? LOCTEXT("Service", "Garage") : FText::GetEmpty();
}

#undef LOCTEXT_NAMESPACE
