// Copyright [Working title]. All rights reserved.

#include "Vehicles/BharatTwoWheelerComponent.h"

#include "Components/SkeletalMeshComponent.h"
#include "Net/UnrealNetwork.h"
#include "Vehicles/BharatVehiclePawn.h"

namespace
{
	constexpr float PersonKg = 70.f;
	/** Below this speed the rider has a foot on the road. */
	constexpr float FootDownKmh = 5.f;
	/** Counter-steer lasts this long after a change of direction. */
	constexpr float CounterSteerSeconds = 0.25f;
	/** A slide wider than this angle throws the bike down. */
	constexpr float SlideOutDeg = 28.f;
}

UBharatTwoWheelerComponent::UBharatTwoWheelerComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	SetIsReplicatedByDefault(true);
}

void UBharatTwoWheelerComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UBharatTwoWheelerComponent, bFallen);
}

void UBharatTwoWheelerComponent::Configure(const FBharatVehicleRow& Row, const FBharatVehiclePhysicsRow& Physics)
{
	bActive = FBharatVehicleStatics::ClassFromId(Row.Class) == EBharatVehicleClass::TwoWheeler;
	KerbMassKg = Row.MassKg;
	UprightStrength = Physics.UprightStrength;
	CogHeightM = Physics.CogHeightM;
	SetComponentTickEnabled(bActive);
}

ABharatVehiclePawn* UBharatTwoWheelerComponent::GetVehicle() const
{
	return Cast<ABharatVehiclePawn>(GetOwner());
}

float UBharatTwoWheelerComponent::GetLeanDegrees() const
{
	return static_cast<float>(GetOwner()->GetActorRotation().Roll);
}

bool UBharatTwoWheelerComponent::IsFootDown() const
{
	const ABharatVehiclePawn* Vehicle = GetVehicle();
	return bActive && !bFallen && Vehicle && Vehicle->GetSpeedKmh() < FootDownKmh;
}

void UBharatTwoWheelerComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	ABharatVehiclePawn* Vehicle = GetVehicle();
	USkeletalMeshComponent* Mesh = Vehicle ? Vehicle->GetMesh() : nullptr;
	if (!bActive || bFallen || !Mesh || !Mesh->IsSimulatingPhysics() || DeltaTime <= 0.f)
	{
		SteerBias = 0.f;
		return;
	}
	const FVector Forward = Vehicle->GetActorForwardVector();
	const FVector Velocity = Vehicle->GetVelocity();
	const FVector AngularVelocity = Mesh->GetPhysicsAngularVelocityInRadians();
	const double SpeedMs = Velocity.Size2D() / 100.0;
	const float SpeedKmh = Vehicle->GetSpeedKmh();
	const double Grip = Vehicle->GetTyreGrip();

	// The lean that balances the turn the bike is in, never more than the tyres hold.
	const double MaxLean = bharat::rules::MaxLeanDeg(Grip);
	const double TargetLean = SpeedKmh < FootDownKmh ? 0.0
		: FMath::Clamp(bharat::rules::EquilibriumLeanDeg(SpeedMs * AngularVelocity.Z), -MaxLean, MaxLean);
	if (FMath::Sign(TargetLean) != FMath::Sign(LastTargetLean) || FMath::Abs(TargetLean - LastTargetLean) > 8.0)
	{
		LeanPhase = 0.f;
		LastTargetLean = static_cast<float>(TargetLean);
	}
	LeanPhase = FMath::Min(1.f, LeanPhase + DeltaTime / CounterSteerSeconds);
	const double Lean = GetLeanDegrees();
	SteerBias = SpeedKmh < 15.f ? 0.f : FMath::Clamp(static_cast<float>(bharat::rules::CounterSteerDeg(TargetLean, Lean, SpeedKmh, LeanPhase)) / 35.f, -0.2f, 0.2f);

	// The rider's balance as a spring towards the target lean. A pillion weakens it, most of all at walking pace.
	const int32 Occupants = Vehicle->GetOccupantCount();
	const double Penalty = bharat::rules::PillionBalancePenalty(KerbMassKg, PersonKg, PersonKg * FMath::Max(0, Occupants - 1));
	const double SlowShare = 1.0 - FMath::Clamp(SpeedKmh / 30.0, 0.0, 1.0);
	const double Strength = UprightStrength * (1.0 - 0.5 * Penalty * SlowShare);
	const double LeanError = FMath::DegreesToRadians(TargetLean - Lean);
	// A positive roll in Unreal turns against the +X axis, hence the signs.
	const double LeanRate = -FVector::DotProduct(AngularVelocity, Forward);
	const double Acceleration = Strength * (90.0 * LeanError - 14.0 * LeanRate);
	Mesh->AddTorqueInRadians(Forward * -Acceleration, NAME_None, true);

	if (!Vehicle->HasAuthority() || Occupants == 0)
	{
		return;
	}
	const double SlideDeg = SpeedKmh > 15.f ? FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(FVector::DotProduct(Velocity, Vehicle->GetActorRightVector())), FMath::Max(1.0, FMath::Abs(FVector::DotProduct(Velocity, Forward))))) : 0.0;
	const bool bBeyondGrip = FMath::Abs(Lean) > MaxLean + 12.0 || SlideDeg > SlideOutDeg;
	SecondsBeyondGrip = bBeyondGrip ? SecondsBeyondGrip + DeltaTime : 0.f;
	if (SecondsBeyondGrip > 0.3f)
	{
		Fall(SpeedKmh);
	}
}

void UBharatTwoWheelerComponent::Fall(float SpeedKmh)
{
	ABharatVehiclePawn* Vehicle = GetVehicle();
	if (!bActive || bFallen || !Vehicle || !Vehicle->HasAuthority())
	{
		return;
	}
	bFallen = true;
	SecondsBeyondGrip = 0.f;
	OnRep_Fallen();
	Vehicle->ThrowRiders(SpeedKmh);
}

void UBharatTwoWheelerComponent::StandUp()
{
	ABharatVehiclePawn* Vehicle = GetVehicle();
	if (!bFallen || !Vehicle || !Vehicle->HasAuthority())
	{
		return;
	}
	bFallen = false;
	const FRotator Rotation(0.0, Vehicle->GetActorRotation().Yaw, 0.0);
	Vehicle->SetActorLocationAndRotation(Vehicle->GetActorLocation() + FVector(0.0, 0.0, CogHeightM * 50.0), Rotation, false, nullptr, ETeleportType::ResetPhysics);
	OnRep_Fallen();
}

void UBharatTwoWheelerComponent::OnRep_Fallen()
{
	SteerBias = 0.f;
	if (USkeletalMeshComponent* Mesh = GetVehicle() ? GetVehicle()->GetMesh() : nullptr)
	{
		Mesh->WakeAllRigidBodies();
	}
}
