// Copyright [Working title]. All rights reserved.

#include "Law/BharatCctvCamera.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Law/BharatEvidenceSubsystem.h"
#include "Law/BharatGameplayHelpers.h"

ABharatCctvCamera::ABharatCctvCamera()
{
	PrimaryActorTick.bCanEverTick = false;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RootComponent = Mesh;
}

void ABharatCctvCamera::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority())
	{
		if (UBharatEvidenceSubsystem* Evidence = GetWorld()->GetSubsystem<UBharatEvidenceSubsystem>())
		{
			Evidence->RegisterCamera(this);
		}
	}
}

void ABharatCctvCamera::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UBharatEvidenceSubsystem* Evidence = GetWorld() ? GetWorld()->GetSubsystem<UBharatEvidenceSubsystem>() : nullptr)
	{
		Evidence->UnregisterCamera(this);
	}
	Super::EndPlay(EndPlayReason);
}

FString ABharatCctvCamera::GetCameraId() const
{
	return CameraIdOverride.IsEmpty() ? GetName() : CameraIdOverride;
}

bool ABharatCctvCamera::IsInViewCone(const FTransform& CameraTransform, const FVector& Point, float RangeCm, float HalfFovDeg)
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

bool ABharatCctvCamera::CanSee(const FVector& Point, const AActor* Ignore) const
{
	if (!bWorking || !IsInViewCone(GetActorTransform(), Point, RangeM * 100.f, HalfFovDeg))
	{
		return false;
	}
	return BharatGameplay::HasLineOfSight(GetWorld(), GetActorLocation(), Point, this, Ignore);
}
