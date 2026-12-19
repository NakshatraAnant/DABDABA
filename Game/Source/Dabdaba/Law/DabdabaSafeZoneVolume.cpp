// Copyright DABDABA. All rights reserved.

#include "Law/DabdabaSafeZoneVolume.h"

#include "Combat/DabdabaCombatComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SphereComponent.h"
#include "Core/DabdabaCollision.h"
#include "Economy/DabdabaEconomyTypes.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Law/DabdabaLawSubsystem.h"

ADabdabaSafeZoneVolume::ADabdabaSafeZoneVolume()
{
	PrimaryActorTick.bCanEverTick = false;
	// Every phone needs the zones to stop predicted fire and show the HUD badge, so the actor exists everywhere.
	bReplicates = false;

	Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->SetCollisionProfileName(DabdabaCollision::ZoneVolumeProfile);
	Box->SetBoxExtent(FVector(1000.f, 1000.f, 500.f));
	Box->SetGenerateOverlapEvents(true);
	RootComponent = Box;

	Sphere = CreateDefaultSubobject<USphereComponent>(TEXT("Sphere"));
	Sphere->SetupAttachment(Box);
	Sphere->SetCollisionProfileName(DabdabaCollision::ZoneVolumeProfile);
	Sphere->SetSphereRadius(5000.f);
	Sphere->SetGenerateOverlapEvents(true);
}

void ADabdabaSafeZoneVolume::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	UpdateShapes();
}

void ADabdabaSafeZoneVolume::UpdateShapes()
{
	const bool bSphere = bUseSphere || Kind == EDabdabaSafeZoneKind::PlayerHome;
	Box->SetCollisionEnabled(bSphere ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryOnly);
	Sphere->SetCollisionEnabled(bSphere ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	Box->SetHiddenInGame(true);
	Sphere->SetHiddenInGame(true);
}

void ADabdabaSafeZoneVolume::ApplyDataRadius()
{
	if (Kind == EDabdabaSafeZoneKind::PlayerHome)
	{
		Sphere->SetSphereRadius(DabdabaEconomy::GetEconomyRules(this).PropertySafeZoneRadiusM * 100.f);
	}
}

void ADabdabaSafeZoneVolume::BeginPlay()
{
	Super::BeginPlay();
	ApplyDataRadius();
	UpdateShapes();
	Box->OnComponentBeginOverlap.AddDynamic(this, &ADabdabaSafeZoneVolume::HandleBeginOverlap);
	Sphere->OnComponentBeginOverlap.AddDynamic(this, &ADabdabaSafeZoneVolume::HandleBeginOverlap);
	Box->OnComponentEndOverlap.AddDynamic(this, &ADabdabaSafeZoneVolume::HandleEndOverlap);
	Sphere->OnComponentEndOverlap.AddDynamic(this, &ADabdabaSafeZoneVolume::HandleEndOverlap);
	if (UDabdabaLawSubsystem* Law = GetWorld()->GetSubsystem<UDabdabaLawSubsystem>())
	{
		Law->RegisterSafeZone(this);
	}
}

void ADabdabaSafeZoneVolume::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UDabdabaLawSubsystem* Law = GetWorld() ? GetWorld()->GetSubsystem<UDabdabaLawSubsystem>() : nullptr)
	{
		Law->UnregisterSafeZone(this);
	}
	Super::EndPlay(EndPlayReason);
}

bool ADabdabaSafeZoneVolume::EncompassesPoint(const FVector& Point) const
{
	if (bUseSphere || Kind == EDabdabaSafeZoneKind::PlayerHome)
	{
		return FVector::DistSquared(Sphere->GetComponentLocation(), Point) <= FMath::Square(Sphere->GetScaledSphereRadius());
	}
	// Box in its own rotated frame.
	const FVector Local = Box->GetComponentTransform().InverseTransformPositionNoScale(Point);
	const FVector Extent = Box->GetScaledBoxExtent();
	return FMath::Abs(Local.X) <= Extent.X && FMath::Abs(Local.Y) <= Extent.Y && FMath::Abs(Local.Z) <= Extent.Z;
}

void ADabdabaSafeZoneVolume::HandleBeginOverlap(UPrimitiveComponent*, AActor* OtherActor, UPrimitiveComponent*, int32, bool, const FHitResult&)
{
	APawn* Pawn = Cast<APawn>(OtherActor);
	if (!Pawn)
	{
		return;
	}
	if (HasAuthority())
	{
		// Weapons away on entry; the combat component also refuses to draw or fire inside.
		if (UDabdabaCombatComponent* Combat = Pawn->FindComponentByClass<UDabdabaCombatComponent>())
		{
			Combat->HolsterForSafeZone();
		}
	}
	OnPawnEntered.Broadcast(this, Pawn);
}

void ADabdabaSafeZoneVolume::HandleEndOverlap(UPrimitiveComponent*, AActor* OtherActor, UPrimitiveComponent*, int32)
{
	if (APawn* Pawn = Cast<APawn>(OtherActor))
	{
		OnPawnLeft.Broadcast(this, Pawn);
	}
}
