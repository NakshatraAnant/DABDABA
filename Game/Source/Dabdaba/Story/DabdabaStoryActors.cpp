// Copyright DABDABA. All rights reserved.

#include "Story/DabdabaStoryActors.h"

#include "CollisionQueryParams.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/DabdabaCollision.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Story/DabdabaStoryComponent.h"
#include "Story/DabdabaStoryDirector.h"

namespace DabdabaStoryActorsPrivate
{
	/** The context button reaches 2.5 m; the rest covers movement while the request travels. */
	constexpr double UseRoomCm = 350.0;
	constexpr double StoreyCm = 300.0;
	constexpr double GuardEyeHeightCm = 165.0;
	constexpr double RunningSpeedCms = 280.0;
}

ADabdabaStoryPoint::ADabdabaStoryPoint()
{
	PrimaryActorTick.bCanEverTick = false;
	// Placed in the level and loaded on every machine; the address lets a client name it in a request.
	bReplicates = true;
	NetDormancy = DORM_Initial;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Figure = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Figure"));
	Figure->SetupAttachment(Root);
	Reach = CreateDefaultSubobject<UBoxComponent>(TEXT("Reach"));
	Reach->SetupAttachment(Root);
	Reach->SetBoxExtent(FVector(80.0, 80.0, 110.0));
	Reach->SetCollisionProfileName(DabdabaCollision::InteractableProfile);
}

void ADabdabaStoryPoint::BeginPlay()
{
	Super::BeginPlay();
	if (UDabdabaStoryDirector* Director = UDabdabaStoryDirector::Get(this))
	{
		Director->RegisterPoint(this);
	}
}

void ADabdabaStoryPoint::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UDabdabaStoryDirector* Director = UDabdabaStoryDirector::Get(this))
	{
		Director->UnregisterPoint(this);
	}
	Super::EndPlay(EndPlayReason);
}

bool ADabdabaStoryPoint::Contains(const FVector& Location) const
{
	// Flat distance, within one storey: a person upstairs has not arrived.
	return FVector::DistSquared2D(Location, GetActorLocation()) <= FMath::Square(RadiusCm) && FMath::Abs(Location.Z - GetActorLocation().Z) <= DabdabaStoryActorsPrivate::StoreyCm;
}

bool ADabdabaStoryPoint::IsInReach(const FVector& Location) const
{
	return FVector::DistSquared(Location, GetActorLocation()) <= FMath::Square(DabdabaStoryActorsPrivate::UseRoomCm);
}

bool ADabdabaStoryPoint::CanInteract(APawn* User) const
{
	const UDabdabaStoryComponent* Story = UDabdabaStoryComponent::Get(User);
	return Story && Story->CanUse(*this);
}

FText ADabdabaStoryPoint::GetInteractionLabel(APawn* User) const
{
	const UDabdabaStoryComponent* Story = UDabdabaStoryComponent::Get(User);
	return Story && Story->CanUse(*this) ? Story->GetUseLabel() : FText::GetEmpty();
}

void ADabdabaStoryPoint::Interact(APawn* User)
{
	if (UDabdabaStoryComponent* Story = UDabdabaStoryComponent::Get(User))
	{
		Story->ServerUse(this);
	}
}

ADabdabaStoryGuard::ADabdabaStoryGuard()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.05f;
	bReplicates = true;
	SetReplicatingMovement(true);
	SetCanBeDamaged(false);
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Figure = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Figure"));
	Figure->SetupAttachment(Root);
	Figure->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ADabdabaStoryGuard::BeginPlay()
{
	Super::BeginPlay();
	for (const FVector& Stop : Patrol)
	{
		Route.Add(GetActorTransform().TransformPosition(Stop));
	}
	SetActorTickEnabled(HasAuthority() && Route.Num() > 0);
	if (UDabdabaStoryDirector* Director = UDabdabaStoryDirector::Get(this))
	{
		Director->RegisterGuard(this);
	}
}

void ADabdabaStoryGuard::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UDabdabaStoryDirector* Director = UDabdabaStoryDirector::Get(this))
	{
		Director->UnregisterGuard(this);
	}
	Super::EndPlay(EndPlayReason);
}

void ADabdabaStoryGuard::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Route.IsValidIndex(NextStop))
	{
		return;
	}
	if (PauseLeft > 0.f)
	{
		PauseLeft -= DeltaSeconds;
		return;
	}
	const FVector Here = GetActorLocation();
	const FVector Way = Route[NextStop] - Here;
	const FVector There = FMath::VInterpConstantTo(Here, Route[NextStop], DeltaSeconds, WalkSpeedCms);
	const FRotator Facing = Way.Size2D() < 1.0 ? GetActorRotation() : FMath::RInterpConstantTo(GetActorRotation(), FRotator(0.0, Way.Rotation().Yaw, 0.0), DeltaSeconds, 180.f);
	SetActorLocationAndRotation(There, Facing);
	if (There.Equals(Route[NextStop], 5.0))
	{
		NextStop = (NextStop + 1) % Route.Num();
		PauseLeft = PauseSeconds;
	}
}

bool ADabdabaStoryGuard::Observe(const APawn& Intruder, dabdaba::rules::history::FStealthState& State, float DeltaSeconds) const
{
	dabdaba::rules::history::FStealthConfig Config;
	Config.ViewRangeM = ViewRangeM;
	Config.ViewHalfAngleDeg = ViewHalfAngleDeg;
	// Being there at all is the offence, so a couple of seconds in plain view are enough, and a runner has fewer.
	Config.BaseGainPerSecond = 0.6;
	Config.DecayPerSecond = 0.15;

	const FVector Eye = GetActorLocation() + FVector(0.0, 0.0, DabdabaStoryActorsPrivate::GuardEyeHeightCm);
	const FVector Target = Intruder.GetPawnViewLocation();
	const FVector Way = Target - Eye;
	dabdaba::rules::history::FStealthObservation Seen;
	Seen.DistanceM = Way.Size() / 100.0;
	Seen.AngleDeg = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Way.GetSafeNormal2D(), GetActorForwardVector().GetSafeNormal2D()), -1.0, 1.0)));
	Seen.bRunning = Intruder.GetVelocity().Size2D() > DabdabaStoryActorsPrivate::RunningSpeedCms;
	Seen.bLineOfSight = false;
	if (Seen.DistanceM <= ViewRangeM)
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(DabdabaStoryGuard), false, this);
		Params.AddIgnoredActor(&Intruder);
		Seen.bLineOfSight = !GetWorld()->LineTraceTestByChannel(Eye, Target, DabdabaCollision::LineOfSight, Params);
	}
	return dabdaba::rules::history::StepSuspicion(Config, State, Seen, DeltaSeconds) == dabdaba::rules::history::EStealthEvent::Searched;
}
