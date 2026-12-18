// Copyright [Working title]. All rights reserved.

#include "Law/BharatSafeZoneVolume.h"

#include "Combat/BharatCombatComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SphereComponent.h"
#include "Core/BharatCollision.h"
#include "Economy/BharatEconomyTypes.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Law/BharatLawSubsystem.h"

ABharatSafeZoneVolume::ABharatSafeZoneVolume()
{
	PrimaryActorTick.bCanEverTick = false;
	// Every phone needs the zones to stop predicted fire and show the HUD badge, so the actor exists everywhere.
	bReplicates = false;

	Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->SetCollisionProfileName(BharatCollision::ZoneVolumeProfile);
	Box->SetBoxExtent(FVector(1000.f, 1000.f, 500.f));
	Box->SetGenerateOverlapEvents(true);
	RootComponent = Box;

	Sphere = CreateDefaultSubobject<USphereComponent>(TEXT("Sphere"));
	Sphere->SetupAttachment(Box);
	Sphere->SetCollisionProfileName(BharatCollision::ZoneVolumeProfile);
	Sphere->SetSphereRadius(5000.f);
	Sphere->SetGenerateOverlapEvents(true);
}

void ABharatSafeZoneVolume::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	UpdateShapes();
}

void ABharatSafeZoneVolume::UpdateShapes()
{
	const bool bSphere = bUseSphere || Kind == EBharatSafeZoneKind::PlayerHome;
	Box->SetCollisionEnabled(bSphere ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryOnly);
	Sphere->SetCollisionEnabled(bSphere ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	Box->SetHiddenInGame(true);
	Sphere->SetHiddenInGame(true);
}

void ABharatSafeZoneVolume::ApplyDataRadius()
{
	if (Kind == EBharatSafeZoneKind::PlayerHome)
	{
		Sphere->SetSphereRadius(BharatEconomy::GetEconomyRules(this).PropertySafeZoneRadiusM * 100.f);
	}
}

void ABharatSafeZoneVolume::BeginPlay()
{
	Super::BeginPlay();
	ApplyDataRadius();
	UpdateShapes();
	Box->OnComponentBeginOverlap.AddDynamic(this, &ABharatSafeZoneVolume::HandleBeginOverlap);
	Sphere->OnComponentBeginOverlap.AddDynamic(this, &ABharatSafeZoneVolume::HandleBeginOverlap);
	Box->OnComponentEndOverlap.AddDynamic(this, &ABharatSafeZoneVolume::HandleEndOverlap);
	Sphere->OnComponentEndOverlap.AddDynamic(this, &ABharatSafeZoneVolume::HandleEndOverlap);
	if (UBharatLawSubsystem* Law = GetWorld()->GetSubsystem<UBharatLawSubsystem>())
	{
		Law->RegisterSafeZone(this);
	}
}

void ABharatSafeZoneVolume::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UBharatLawSubsystem* Law = GetWorld() ? GetWorld()->GetSubsystem<UBharatLawSubsystem>() : nullptr)
	{
		Law->UnregisterSafeZone(this);
	}
	Super::EndPlay(EndPlayReason);
}

bool ABharatSafeZoneVolume::EncompassesPoint(const FVector& Point) const
{
	if (bUseSphere || Kind == EBharatSafeZoneKind::PlayerHome)
	{
		return FVector::DistSquared(Sphere->GetComponentLocation(), Point) <= FMath::Square(Sphere->GetScaledSphereRadius());
	}
	// Box in its own rotated frame.
	const FVector Local = Box->GetComponentTransform().InverseTransformPositionNoScale(Point);
	const FVector Extent = Box->GetScaledBoxExtent();
	return FMath::Abs(Local.X) <= Extent.X && FMath::Abs(Local.Y) <= Extent.Y && FMath::Abs(Local.Z) <= Extent.Z;
}

void ABharatSafeZoneVolume::HandleBeginOverlap(UPrimitiveComponent*, AActor* OtherActor, UPrimitiveComponent*, int32, bool, const FHitResult&)
{
	APawn* Pawn = Cast<APawn>(OtherActor);
	if (!Pawn)
	{
		return;
	}
	if (HasAuthority())
	{
		// Weapons away on entry; the combat component also refuses to draw or fire inside.
		if (UBharatCombatComponent* Combat = Pawn->FindComponentByClass<UBharatCombatComponent>())
		{
			Combat->HolsterForSafeZone();
		}
	}
	OnPawnEntered.Broadcast(this, Pawn);
}

void ABharatSafeZoneVolume::HandleEndOverlap(UPrimitiveComponent*, AActor* OtherActor, UPrimitiveComponent*, int32)
{
	if (APawn* Pawn = Cast<APawn>(OtherActor))
	{
		OnPawnLeft.Broadcast(this, Pawn);
	}
}
