// Copyright DABDABA. All rights reserved.

#include "World/DabdabaTrafficVehicleActor.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Look/DabdabaVehicleLook.h"
#include "World/DabdabaTrafficSubsystem.h"
#include "World/DabdabaWorldTypes.h"

ADabdabaTrafficVehicleActor::ADabdabaTrafficVehicleActor()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;
	SetCanBeDamaged(false);

	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	RootComponent = Body;
	Body->SetMobility(EComponentMobility::Movable);
	Body->SetCollisionProfileName(UCollisionProfile::BlockAllDynamic_ProfileName);
	Body->SetSimulatePhysics(false);
	Body->SetNotifyRigidBodyCollision(true);
	Body->SetGenerateOverlapEvents(false);
	Body->CastShadow = true;
	Body->bCastDynamicShadow = true;
}

FVector ADabdabaTrafficVehicleActor::PlaceholderSize(FName Row, bool bTwoWheeler)
{
	if (bTwoWheeler)
	{
		return FVector(200.0, 80.0, 120.0);
	}
	const FString Id = Row.ToString();
	if (Id.StartsWith(TEXT("auto")))
	{
		return FVector(265.0, 130.0, 170.0);
	}
	if (Id.Contains(TEXT("suv")) || Id.Contains(TEXT("jeep")))
	{
		return FVector(450.0, 185.0, 180.0);
	}
	if (Id.Contains(TEXT("ambulance")))
	{
		return FVector(500.0, 190.0, 230.0);
	}
	return FVector(400.0, 170.0, 150.0);
}

void ADabdabaTrafficVehicleActor::AssignAgent(const FDabdabaTrafficAgentRef& InRef, FName InVehicleRow, bool bTwoWheeler)
{
	AgentRef = InRef;
	if (VehicleRow != InVehicleRow || !Body->GetStaticMesh())
	{
		VehicleRow = InVehicleRow;
		UStaticMesh* Mesh = nullptr;
		if (const UDabdabaTrafficVisualSet* Visuals = UDabdabaTrafficVisualSet::Load())
		{
			if (const TSoftObjectPtr<UStaticMesh>* Soft = Visuals->VehicleMeshes.Find(VehicleRow))
			{
				Mesh = Soft->LoadSynchronous();
			}
		}
		if (Mesh)
		{
			Body->SetStaticMesh(Mesh);
			Body->SetRelativeScale3D(FVector::OneVector);
		}
		else
		{
			// Placeholder: the engine cube (100 cm) scaled to the class's real size, raised to sit on the road.
			static UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
			Body->SetStaticMesh(Cube);
			Body->SetRelativeScale3D(PlaceholderSize(VehicleRow, bTwoWheeler) / 100.0);
		}
	}
	if (GetNetMode() != NM_DedicatedServer)
	{
		// The same agent looks the same on every phone, and most city vehicles carry a few knocks.
		const uint64 Seed = FDabdabaTrafficPopulation::AgentSeed(FDabdabaWorldStatics::GetSettings(this), AgentRef);
		UDabdabaVehicleLookComponent::ApplyWear(*Body, this, VehicleRow, UDabdabaVehicleLookComponent::WearFor(this, VehicleRow, Seed, 0.02f * static_cast<float>(Seed % 11ull)));
	}
	SetActorHiddenInGame(false);
	SetActorEnableCollision(true);
	if (!Body->OnComponentHit.IsAlreadyBound(this, &ADabdabaTrafficVehicleActor::HandleHit))
	{
		Body->OnComponentHit.AddDynamic(this, &ADabdabaTrafficVehicleActor::HandleHit);
	}
}

void ADabdabaTrafficVehicleActor::Release()
{
	AgentRef = FDabdabaTrafficAgentRef();
	SetActorHiddenInGame(true);
	SetActorEnableCollision(false);
}

void ADabdabaTrafficVehicleActor::HandleHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	// Only the phone whose player caused the hit asks for promotion, and only once per second per actor.
	const APawn* OtherPawn = Cast<APawn>(OtherActor);
	if (!AgentRef.IsValid() || !OtherPawn || !OtherPawn->IsLocallyControlled())
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - LastHitReportSeconds < 1.0)
	{
		return;
	}
	LastHitReportSeconds = Now;
	if (UDabdabaTrafficSubsystem* Traffic = GetWorld()->GetSubsystem<UDabdabaTrafficSubsystem>())
	{
		Traffic->RequestPromotion(AgentRef, EDabdabaPromotionReason::Crash);
	}
}
