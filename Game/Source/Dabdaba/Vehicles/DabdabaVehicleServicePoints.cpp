// Copyright DABDABA. All rights reserved.

#include "Vehicles/DabdabaVehicleServicePoints.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/DabdabaCollision.h"
#include "GameFramework/Pawn.h"

#define LOCTEXT_NAMESPACE "DabdabaVehicleServicePoints"

ADabdabaVehiclePointBase::ADabdabaVehiclePointBase()
{
	// Placed in the level and loaded on every machine; nothing on it changes, so it needs a net address, not updates.
	bReplicates = true;
	NetDormancy = DORM_Initial;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	RootComponent = Mesh;
	Reach = CreateDefaultSubobject<UBoxComponent>(TEXT("Reach"));
	Reach->SetupAttachment(Mesh);
	Reach->SetBoxExtent(FVector(80.0, 80.0, 110.0));
	Reach->SetCollisionProfileName(DabdabaCollision::InteractableProfile);
}

bool ADabdabaVehiclePointBase::CanInteract(APawn* User) const
{
	return IsValid(User) && FVector::DistSquared(User->GetActorLocation(), GetActorLocation()) < FMath::Square(800.0);
}

void ADabdabaVehiclePointBase::Interact(APawn* User)
{
	OnUsed.Broadcast(this, User);
}

FText ADabdabaFuelPump::GetInteractionLabel(APawn* User) const
{
	return CanInteract(User) ? LOCTEXT("Fuel", "Fill up") : FText::GetEmpty();
}

FText ADabdabaVehicleServicePoint::GetInteractionLabel(APawn* User) const
{
	return CanInteract(User) ? LOCTEXT("Service", "Garage") : FText::GetEmpty();
}

#undef LOCTEXT_NAMESPACE
