// Copyright [Working title]. All rights reserved.

#include "Law/BharatTrafficCamera.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Law/BharatGameplayHelpers.h"
#include "Law/BharatTrafficLawSubsystem.h"
#include "Vehicles/BharatVehiclePawn.h"
#include "World/BharatWorldTypes.h"

ABharatTrafficCamera::ABharatTrafficCamera()
{
	bReplicates = true;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	RootComponent = Mesh;
}

void ABharatTrafficCamera::BeginPlay()
{
	Super::BeginPlay();
	if (UBharatTrafficLawSubsystem* TrafficLaw = GetWorld()->GetSubsystem<UBharatTrafficLawSubsystem>())
	{
		TrafficLaw->RegisterCamera(this);
	}
}

void ABharatTrafficCamera::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UBharatTrafficLawSubsystem* TrafficLaw = GetWorld()->GetSubsystem<UBharatTrafficLawSubsystem>())
	{
		TrafficLaw->UnregisterCamera(this);
	}
	Super::EndPlay(EndPlayReason);
}

bool ABharatTrafficCamera::IsInView(const FTransform& Camera, const FVector& Target, double RangeCm, double FovDegrees)
{
	const FVector Offset = Target - Camera.GetLocation();
	const double Distance = Offset.Size();
	if (Distance > RangeCm)
	{
		return false;
	}
	if (Distance < 1.0)
	{
		return true;
	}
	return FVector::DotProduct(Camera.GetUnitAxis(EAxis::X), Offset / Distance) >= FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(FovDegrees, 1.0, 360.0) * 0.5));
}

bool ABharatTrafficCamera::CanSee(const ABharatVehiclePawn& Vehicle) const
{
	const FBharatTrafficSettingsRow& Settings = FBharatWorldStatics::GetSettings(this);
	const double Range = (RangeOverrideM > 0.f ? RangeOverrideM : Settings.CameraRangeM) * 100.0;
	const FVector Target = Vehicle.GetActorLocation() + FVector(0.0, 0.0, 100.0);
	return IsInView(GetActorTransform(), Target, Range, Settings.CameraFovDeg) && BharatGameplay::HasLineOfSight(GetWorld(), GetActorLocation(), Target, this, &Vehicle);
}

void ABharatTrafficCamera::Flash()
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (HasAuthority() && Now - LastFlashSeconds > 1.0)
	{
		LastFlashSeconds = Now;
		MulticastFlash();
	}
}

void ABharatTrafficCamera::MulticastFlash_Implementation()
{
	OnFlash.Broadcast();
}

ABharatTrafficLawNoParkingZone::ABharatTrafficLawNoParkingZone()
{
	Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->SetBoxExtent(FVector(500.0, 200.0, 200.0));
	Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RootComponent = Box;
}

void ABharatTrafficLawNoParkingZone::BeginPlay()
{
	Super::BeginPlay();
	if (UBharatTrafficLawSubsystem* TrafficLaw = GetWorld()->GetSubsystem<UBharatTrafficLawSubsystem>())
	{
		TrafficLaw->RegisterNoParkingZone(this);
	}
}

void ABharatTrafficLawNoParkingZone::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UBharatTrafficLawSubsystem* TrafficLaw = GetWorld()->GetSubsystem<UBharatTrafficLawSubsystem>())
	{
		TrafficLaw->UnregisterNoParkingZone(this);
	}
	Super::EndPlay(EndPlayReason);
}

bool ABharatTrafficLawNoParkingZone::EncompassesPoint(const FVector& Point) const
{
	const FVector Local = Box->GetComponentTransform().InverseTransformPosition(Point);
	const FVector Extent = Box->GetUnscaledBoxExtent();
	return FMath::Abs(Local.X) <= Extent.X && FMath::Abs(Local.Y) <= Extent.Y && FMath::Abs(Local.Z) <= Extent.Z;
}
