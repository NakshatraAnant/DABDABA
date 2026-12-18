// Copyright [Working title]. All rights reserved.

#include "Jobs/BharatVendorCart.h"

#include "Character/BharatCharacter.h"
#include "Components/StaticMeshComponent.h"
#include "Core/BharatCollision.h"
#include "Engine/World.h"
#include "Jobs/BharatJobSubsystem.h"
#include "Net/UnrealNetwork.h"

ABharatVendorCart::ABharatVendorCart()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetCollisionProfileName(TEXT("BlockAll"));
	Mesh->SetCollisionResponseToChannel(BharatCollision::Interaction, ECR_Block);
	RootComponent = Mesh;
}

void ABharatVendorCart::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABharatVendorCart, Vendor);
	DOREPLIFETIME(ABharatVendorCart, Board);
}

void ABharatVendorCart::BeginPlay()
{
	Super::BeginPlay();
	if (UBharatJobSubsystem* Jobs = GetWorld()->GetSubsystem<UBharatJobSubsystem>())
	{
		Jobs->RegisterCart(this);
	}
}

void ABharatVendorCart::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UBharatJobSubsystem* Jobs = GetWorld() ? GetWorld()->GetSubsystem<UBharatJobSubsystem>() : nullptr)
	{
		Jobs->UnregisterCart(this);
	}
	Super::EndPlay(EndPlayReason);
}

FText ABharatVendorCart::GetInteractionLabel(APawn* User) const
{
	return CanInteract(User) ? NSLOCTEXT("BharatJobs", "CartBuy", "Buy") : FText::GetEmpty();
}

bool ABharatVendorCart::CanInteract(APawn* User) const
{
	return Vendor && User && User != Vendor;
}

void ABharatVendorCart::Interact(APawn* User)
{
	if (CanInteract(User))
	{
		OnCartOpened.Broadcast(this, User);
	}
}
