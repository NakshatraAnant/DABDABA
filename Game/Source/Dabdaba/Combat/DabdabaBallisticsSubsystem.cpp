// Copyright DABDABA. All rights reserved.

#include "Combat/DabdabaBallisticsSubsystem.h"

#include "Combat/DabdabaCombatComponent.h"
#include "Combat/DabdabaCombatTypes.h"
#include "Combat/DabdabaLagCompensationComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Core/DabdabaCollision.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Law/DabdabaGameplayHelpers.h"
#include "PhysicalMaterials/PhysicalMaterial.h"

namespace
{
	/** Bullets live at most this long; past that they are below any meaningful energy at our ranges. */
	constexpr double MaxFlightS = 3.0;
	constexpr int32 MaxPenetrationsPerShot = 4;
}

bool UDabdabaBallisticsSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UDabdabaBallisticsSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDabdabaBallisticsSubsystem, STATGROUP_Tickables);
}

void UDabdabaBallisticsSubsystem::RegisterTarget(UDabdabaLagCompensationComponent* Target)
{
	Targets.AddUnique(Target);
}

void UDabdabaBallisticsSubsystem::UnregisterTarget(UDabdabaLagCompensationComponent* Target)
{
	Targets.Remove(Target);
}

void UDabdabaBallisticsSubsystem::Launch(APawn* Shooter, FName WeaponId, const dabdaba::rules::FFirearmStats& Stats, const FVector& MuzzleCm, const FVector& Direction, double ViewTimeS)
{
	FDabdabaProjectile Projectile;
	Projectile.Shooter = Shooter;
	Projectile.WeaponId = WeaponId;
	Projectile.Stats = Stats;
	Projectile.State.Position = DabdabaCombat::ToVec(MuzzleCm / 100.0);
	Projectile.State.Velocity = DabdabaCombat::ToVec(Direction.GetSafeNormal() * Stats.MuzzleVelocityMps);
	Projectile.ViewTimeS = ViewTimeS;
	Projectile.RemainingPenetrationMm = Stats.PenetrationMmSteel;
	Projectile.AlreadyHit.Add(Shooter);
	Projectiles.Add(MoveTemp(Projectile));
}

void UDabdabaBallisticsSubsystem::Tick(float DeltaTime)
{
	// Fixed sub-steps keep travel and drop identical whatever the server frame time is (and match the rules tests).
	const double StepS = FMath::Max(0.005, static_cast<double>(FDabdabaTuning::Get(this, TEXT("combat.projectile_step_s"))));
	Accumulator += DeltaTime;
	int32 Guard = 0;
	while (Accumulator >= StepS && Guard++ < 16)
	{
		Accumulator -= StepS;
		Step(StepS);
	}
	if (Guard >= 16)
	{
		Accumulator = 0.0; // a long hitch: drop the backlog instead of spiralling
	}
}

void UDabdabaBallisticsSubsystem::Step(double DeltaS)
{
	for (int32 Index = Projectiles.Num() - 1; Index >= 0; --Index)
	{
		if (!StepOne(Projectiles[Index], DeltaS))
		{
			Projectiles.RemoveAtSwap(Index);
		}
	}
}

FString UDabdabaBallisticsSubsystem::GetMaterialId(const UPrimitiveComponent* Component, const FHitResult& Hit)
{
	if (Component)
	{
		static const FString Prefix(TEXT("Penetration."));
		for (const FName& Tag : Component->ComponentTags)
		{
			const FString TagText = Tag.ToString();
			if (TagText.StartsWith(Prefix))
			{
				return TagText.RightChop(Prefix.Len());
			}
		}
	}
	if (const UPhysicalMaterial* Material = Hit.PhysMaterial.Get())
	{
		const FString Name = Material->GetName();
		if (Name.StartsWith(TEXT("PM_")))
		{
			return Name.RightChop(3);
		}
	}
	return FString();
}

bool UDabdabaBallisticsSubsystem::FindCharacterHit(const FDabdabaProjectile& Projectile, const FVector& FromCm, const FVector& ToCm, double TimeAlongS,
	UDabdabaLagCompensationComponent*& OutTarget, double& OutT, FVector& OutCapsuleCenter) const
{
	OutTarget = nullptr;
	OutT = 2.0;
	const double Now = GetWorld()->GetTimeSeconds();
	// Targets are where the shooter saw them, advanced by the bullet's own flight time, never past the present.
	const double SampleTime = FMath::Min(Now, Projectile.ViewTimeS + TimeAlongS);
	for (const TWeakObjectPtr<UDabdabaLagCompensationComponent>& Weak : Targets)
	{
		UDabdabaLagCompensationComponent* Target = Weak.Get();
		if (!Target || Projectile.AlreadyHit.Contains(Target->GetOwner()))
		{
			continue;
		}
		FVector Center;
		float Yaw = 0.f;
		if (!Target->GetRewoundCapsuleCenter(SampleTime, Center, Yaw))
		{
			continue;
		}
		const double T = dabdaba::rules::SegmentCapsuleHit(DabdabaCombat::ToVec(FromCm), DabdabaCombat::ToVec(ToCm), DabdabaCombat::ToVec(Center),
			Target->GetCapsuleHalfHeight(), Target->GetCapsuleRadius());
		if (T >= 0.0 && T < OutT)
		{
			OutT = T;
			OutTarget = Target;
			OutCapsuleCenter = Center;
		}
	}
	return OutTarget != nullptr;
}

bool UDabdabaBallisticsSubsystem::StepOne(FDabdabaProjectile& Projectile, double DeltaS)
{
	UWorld* World = GetWorld();
	if (!World || Projectile.State.TimeS >= MaxFlightS || Projectile.State.TravelledM >= Projectile.Stats.MaxRangeM)
	{
		return false;
	}
	const double GravityZ = World->GetGravityZ() / 100.0;
	const dabdaba::rules::FProjectile Next = dabdaba::rules::StepProjectile(Projectile.State, DeltaS, GravityZ);
	FVector FromCm = DabdabaCombat::FromVec(Projectile.State.Position) * 100.0;
	const FVector ToCm = DabdabaCombat::FromVec(Next.Position) * 100.0;

	for (int32 Pass = 0; Pass <= MaxPenetrationsPerShot; ++Pass)
	{
		// World geometry (not pawns: those are tested against their rewound capsules below).
		FCollisionQueryParams Params(SCENE_QUERY_STAT(DabdabaBullet), false);
		Params.bReturnPhysicalMaterial = true;
		for (const TWeakObjectPtr<AActor>& Hit : Projectile.AlreadyHit)
		{
			Params.AddIgnoredActor(Hit.Get());
		}
		FCollisionObjectQueryParams Objects;
		Objects.AddObjectTypesToQuery(ECC_WorldStatic);
		Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
		Objects.AddObjectTypesToQuery(ECC_Vehicle);
		Objects.AddObjectTypesToQuery(ECC_PhysicsBody);
		FHitResult WorldHit;
		const bool bWorldHit = World->LineTraceSingleByObjectType(WorldHit, FromCm, ToCm, Objects, Params);
		const double WorldT = bWorldHit ? WorldHit.Time : 2.0;

		UDabdabaLagCompensationComponent* Target = nullptr;
		double TargetT = 2.0;
		FVector Center;
		const double SegmentStartTime = Projectile.State.TimeS;
		FindCharacterHit(Projectile, FromCm, ToCm, SegmentStartTime, Target, TargetT, Center);

		if (Target && TargetT <= WorldT)
		{
			const FVector HitCm = FMath::Lerp(FromCm, ToCm, TargetT);
			const float HalfHeight = Target->GetCapsuleHalfHeight();
			const float Radius = Target->GetCapsuleRadius();
			const double HeightFrac = FMath::Clamp((HitCm.Z - (Center.Z - HalfHeight)) / (2.0 * HalfHeight), 0.0, 1.0);
			const FVector Right = Target->GetOwner()->GetActorRightVector();
			const double Lateral = FMath::Clamp(FVector::DotProduct(HitCm - Center, Right) / Radius, -1.0, 1.0);
			const dabdaba::rules::FBodyHit Body = dabdaba::rules::ClassifyBodyHit(HeightFrac, Lateral);
			const double DistanceM = Projectile.State.TravelledM + FVector::Dist(DabdabaCombat::FromVec(Projectile.State.Position) * 100.0, HitCm) / 100.0;
			UDabdabaCombatComponent::ApplyFirearmHit(Projectile.Shooter.Get(), Cast<APawn>(Target->GetOwner()), Projectile.WeaponId, Projectile.Stats,
				DistanceM, Body.Region, Body.bLeft, Projectile.DamageScale, HitCm);
			return false; // bodies stop bullets in this design: no over-penetration through people
		}
		if (!bWorldHit)
		{
			break;
		}
		// A surface: pass through when the material is thin enough for the bullet's remaining steel-equivalent.
		const double Material = DabdabaCombat::MaterialMm(DabdabaCombat::GetCombatRules(this), GetMaterialId(WorldHit.GetComponent(), WorldHit));
		if (Material < 0.0)
		{
			return false;
		}
		const dabdaba::rules::FPenetration Pen = dabdaba::rules::Penetrate(Projectile.RemainingPenetrationMm, Projectile.Stats.PenetrationMmSteel, Material);
		if (!Pen.bPassesThrough)
		{
			return false;
		}
		// Find the exit: trace back from a little way inside towards the entry against the same component.
		const FVector Dir = (ToCm - FromCm).GetSafeNormal();
		const float ExitSearch = FDabdabaTuning::Get(this, TEXT("combat.max_exit_search_cm"));
		FHitResult ExitHit;
		const FVector Inside = WorldHit.ImpactPoint + Dir * ExitSearch;
		FVector ExitPoint = Inside;
		if (WorldHit.GetComponent() && WorldHit.GetComponent()->LineTraceComponent(ExitHit, Inside, WorldHit.ImpactPoint, FCollisionQueryParams(SCENE_QUERY_STAT(DabdabaBulletExit), false)))
		{
			ExitPoint = ExitHit.ImpactPoint + Dir * 1.0;
		}
		Projectile.RemainingPenetrationMm = Pen.RemainingMm;
		// The rules' scale is already cumulative (remaining / initial), so it replaces rather than multiplies.
		Projectile.DamageScale = Pen.DamageScale;
		if (AActor* HitActor = WorldHit.GetActor())
		{
			Projectile.AlreadyHit.AddUnique(HitActor);
		}
		if (FVector::DistSquared(ExitPoint, FromCm) >= FVector::DistSquared(ToCm, FromCm))
		{
			break; // the exit is beyond this step; the next step continues past the wall
		}
		FromCm = ExitPoint;
	}
	Projectile.State = Next;
	return true;
}
