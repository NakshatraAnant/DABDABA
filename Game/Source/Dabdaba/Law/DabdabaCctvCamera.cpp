// Copyright DABDABA. All rights reserved.

#include "Law/DabdabaCctvCamera.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Law/DabdabaEvidenceSubsystem.h"
#include "Law/DabdabaGameplayHelpers.h"

ADabdabaCctvCamera::ADabdabaCctvCamera()
{
	PrimaryActorTick.bCanEverTick = false;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RootComponent = Mesh;
}

void ADabdabaCctvCamera::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority())
	{
		if (UDabdabaEvidenceSubsystem* Evidence = GetWorld()->GetSubsystem<UDabdabaEvidenceSubsystem>())
		{
			Evidence->RegisterCamera(this);
		}
	}
}

void ADabdabaCctvCamera::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UDabdabaEvidenceSubsystem* Evidence = GetWorld() ? GetWorld()->GetSubsystem<UDabdabaEvidenceSubsystem>() : nullptr)
	{
		Evidence->UnregisterCamera(this);
	}
	Super::EndPlay(EndPlayReason);
}

FString ADabdabaCctvCamera::GetCameraId() const
{
	return CameraIdOverride.IsEmpty() ? GetName() : CameraIdOverride;
}

bool ADabdabaCctvCamera::IsInViewCone(const FTransform& CameraTransform, const FVector& Point, float RangeCm, float HalfFovDeg)
{
	const FVector ToPoint = Point - CameraTransform.GetLocation();
	const float Distance = ToPoint.Size();
	if (Distance > RangeCm)
	{
		return false;
	}
	if (Distance <= KINDA_SMALL_NUMBER)
	{
		return true;
	}
	const float CosAngle = FVector::DotProduct(CameraTransform.GetUnitAxis(EAxis::X), ToPoint / Distance);
	return CosAngle >= FMath::Cos(FMath::DegreesToRadians(HalfFovDeg));
}

bool ADabdabaCctvCamera::CanSee(const FVector& Point, const AActor* Ignore) const
{
	if (!bWorking || !IsInViewCone(GetActorTransform(), Point, RangeM * 100.f, HalfFovDeg))
	{
		return false;
	}
	return DabdabaGameplay::HasLineOfSight(GetWorld(), GetActorLocation(), Point, this, Ignore);
}
