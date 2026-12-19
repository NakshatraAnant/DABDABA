// Copyright DABDABA. All rights reserved.

#include "Jobs/DabdabaVendorCart.h"

#include "Character/DabdabaCharacter.h"
#include "Components/StaticMeshComponent.h"
#include "Core/DabdabaCollision.h"
#include "Engine/World.h"
#include "Jobs/DabdabaJobSubsystem.h"
#include "Net/UnrealNetwork.h"

ADabdabaVendorCart::ADabdabaVendorCart()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetCollisionProfileName(TEXT("BlockAll"));
	Mesh->SetCollisionResponseToChannel(DabdabaCollision::Interaction, ECR_Block);
	RootComponent = Mesh;
}

void ADabdabaVendorCart::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADabdabaVendorCart, Vendor);
	DOREPLIFETIME(ADabdabaVendorCart, Board);
}

void ADabdabaVendorCart::BeginPlay()
{
	Super::BeginPlay();
	if (UDabdabaJobSubsystem* Jobs = GetWorld()->GetSubsystem<UDabdabaJobSubsystem>())
	{
		Jobs->RegisterCart(this);
	}
}

void ADabdabaVendorCart::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UDabdabaJobSubsystem* Jobs = GetWorld() ? GetWorld()->GetSubsystem<UDabdabaJobSubsystem>() : nullptr)
	{
		Jobs->UnregisterCart(this);
	}
	Super::EndPlay(EndPlayReason);
}

FText ADabdabaVendorCart::GetInteractionLabel(APawn* User) const
{
	return CanInteract(User) ? NSLOCTEXT("DabdabaJobs", "CartBuy", "Buy") : FText::GetEmpty();
}

bool ADabdabaVendorCart::CanInteract(APawn* User) const
{
	return Vendor && User && User != Vendor;
}

void ADabdabaVendorCart::Interact(APawn* User)
{
	if (CanInteract(User))
	{
		OnCartOpened.Broadcast(this, User);
	}
}
