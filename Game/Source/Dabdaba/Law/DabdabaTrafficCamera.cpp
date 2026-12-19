// Copyright DABDABA. All rights reserved.

#include "Law/DabdabaTrafficCamera.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Law/DabdabaGameplayHelpers.h"
#include "Law/DabdabaTrafficLawSubsystem.h"
#include "Vehicles/DabdabaVehiclePawn.h"
#include "World/DabdabaWorldTypes.h"

ADabdabaTrafficCamera::ADabdabaTrafficCamera()
{
	bReplicates = true;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	RootComponent = Mesh;
}

void ADabdabaTrafficCamera::BeginPlay()
{
	Super::BeginPlay();
	if (UDabdabaTrafficLawSubsystem* TrafficLaw = GetWorld()->GetSubsystem<UDabdabaTrafficLawSubsystem>())
	{
		TrafficLaw->RegisterCamera(this);
	}
}

void ADabdabaTrafficCamera::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UDabdabaTrafficLawSubsystem* TrafficLaw = GetWorld()->GetSubsystem<UDabdabaTrafficLawSubsystem>())
	{
		TrafficLaw->UnregisterCamera(this);
	}
	Super::EndPlay(EndPlayReason);
}

bool ADabdabaTrafficCamera::IsInView(const FTransform& Camera, const FVector& Target, double RangeCm, double FovDegrees)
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

bool ADabdabaTrafficCamera::CanSee(const ADabdabaVehiclePawn& Vehicle) const
{
	const FDabdabaTrafficSettingsRow& Settings = FDabdabaWorldStatics::GetSettings(this);
	const double Range = (RangeOverrideM > 0.f ? RangeOverrideM : Settings.CameraRangeM) * 100.0;
	const FVector Target = Vehicle.GetActorLocation() + FVector(0.0, 0.0, 100.0);
	return IsInView(GetActorTransform(), Target, Range, Settings.CameraFovDeg) && DabdabaGameplay::HasLineOfSight(GetWorld(), GetActorLocation(), Target, this, &Vehicle);
}

void ADabdabaTrafficCamera::Flash()
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (HasAuthority() && Now - LastFlashSeconds > 1.0)
	{
		LastFlashSeconds = Now;
		MulticastFlash();
	}
}

void ADabdabaTrafficCamera::MulticastFlash_Implementation()
{
	OnFlash.Broadcast();
}

ADabdabaTrafficLawNoParkingZone::ADabdabaTrafficLawNoParkingZone()
{
	Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->SetBoxExtent(FVector(500.0, 200.0, 200.0));
	Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RootComponent = Box;
}

void ADabdabaTrafficLawNoParkingZone::BeginPlay()
{
	Super::BeginPlay();
	if (UDabdabaTrafficLawSubsystem* TrafficLaw = GetWorld()->GetSubsystem<UDabdabaTrafficLawSubsystem>())
	{
		TrafficLaw->RegisterNoParkingZone(this);
	}
}

void ADabdabaTrafficLawNoParkingZone::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UDabdabaTrafficLawSubsystem* TrafficLaw = GetWorld()->GetSubsystem<UDabdabaTrafficLawSubsystem>())
	{
		TrafficLaw->UnregisterNoParkingZone(this);
	}
	Super::EndPlay(EndPlayReason);
}

bool ADabdabaTrafficLawNoParkingZone::EncompassesPoint(const FVector& Point) const
{
	const FVector Local = Box->GetComponentTransform().InverseTransformPosition(Point);
	const FVector Extent = Box->GetUnscaledBoxExtent();
	return FMath::Abs(Local.X) <= Extent.X && FMath::Abs(Local.Y) <= Extent.Y && FMath::Abs(Local.Z) <= Extent.Z;
}
