// Copyright [Working title]. All rights reserved.

#include "Combat/BharatBallisticsSubsystem.h"

#include "Combat/BharatCombatComponent.h"
#include "Combat/BharatCombatTypes.h"
#include "Combat/BharatLagCompensationComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Core/BharatCollision.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Law/BharatGameplayHelpers.h"
#include "PhysicalMaterials/PhysicalMaterial.h"

namespace
{
	/** Bullets live at most this long; past that they are below any meaningful energy at our ranges. */
	constexpr double MaxFlightS = 3.0;
	constexpr int32 MaxPenetrationsPerShot = 4;
}

bool UBharatBallisticsSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UBharatBallisticsSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UBharatBallisticsSubsystem, STATGROUP_Tickables);
}

void UBharatBallisticsSubsystem::RegisterTarget(UBharatLagCompensationComponent* Target)
{
	Targets.AddUnique(Target);
}

void UBharatBallisticsSubsystem::UnregisterTarget(UBharatLagCompensationComponent* Target)
{
	Targets.Remove(Target);
}

void UBharatBallisticsSubsystem::Launch(APawn* Shooter, FName WeaponId, const bharat::rules::FFirearmStats& Stats, const FVector& MuzzleCm, const FVector& Direction, double ViewTimeS)
{
	FBharatProjectile Projectile;
	Projectile.Shooter = Shooter;
	Projectile.WeaponId = WeaponId;
	Projectile.Stats = Stats;
	Projectile.State.Position = BharatCombat::ToVec(MuzzleCm / 100.0);
	Projectile.State.Velocity = BharatCombat::ToVec(Direction.GetSafeNormal() * Stats.MuzzleVelocityMps);
	Projectile.ViewTimeS = ViewTimeS;
	Projectile.RemainingPenetrationMm = Stats.PenetrationMmSteel;
	Projectile.AlreadyHit.Add(Shooter);
	Projectiles.Add(MoveTemp(Projectile));
}

void UBharatBallisticsSubsystem::Tick(float DeltaTime)
{
	// Fixed sub-steps keep travel and drop identical whatever the server frame time is (and match the rules tests).
	const double StepS = FMath::Max(0.005, static_cast<double>(FBharatTuning::Get(this, TEXT("combat.projectile_step_s"))));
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

void UBharatBallisticsSubsystem::Step(double DeltaS)
{
	for (int32 Index = Projectiles.Num() - 1; Index >= 0; --Index)
	{
		if (!StepOne(Projectiles[Index], DeltaS))
		{
			Projectiles.RemoveAtSwap(Index);
		}
	}
}

FString UBharatBallisticsSubsystem::GetMaterialId(const UPrimitiveComponent* Component, const FHitResult& Hit)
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

bool UBharatBallisticsSubsystem::FindCharacterHit(const FBharatProjectile& Projectile, const FVector& FromCm, const FVector& ToCm, double TimeAlongS,
	UBharatLagCompensationComponent*& OutTarget, double& OutT, FVector& OutCapsuleCenter) const
{
	OutTarget = nullptr;
	OutT = 2.0;
	const double Now = GetWorld()->GetTimeSeconds();
	// Targets are where the shooter saw them, advanced by the bullet's own flight time, never past the present.
	const double SampleTime = FMath::Min(Now, Projectile.ViewTimeS + TimeAlongS);
	for (const TWeakObjectPtr<UBharatLagCompensationComponent>& Weak : Targets)
	{
		UBharatLagCompensationComponent* Target = Weak.Get();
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
		const double T = bharat::rules::SegmentCapsuleHit(BharatCombat::ToVec(FromCm), BharatCombat::ToVec(ToCm), BharatCombat::ToVec(Center),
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

bool UBharatBallisticsSubsystem::StepOne(FBharatProjectile& Projectile, double DeltaS)
{
	UWorld* World = GetWorld();
	if (!World || Projectile.State.TimeS >= MaxFlightS || Projectile.State.TravelledM >= Projectile.Stats.MaxRangeM)
	{
		return false;
	}
	const double GravityZ = World->GetGravityZ() / 100.0;
	const bharat::rules::FProjectile Next = bharat::rules::StepProjectile(Projectile.State, DeltaS, GravityZ);
	FVector FromCm = BharatCombat::FromVec(Projectile.State.Position) * 100.0;
	const FVector ToCm = BharatCombat::FromVec(Next.Position) * 100.0;

	for (int32 Pass = 0; Pass <= MaxPenetrationsPerShot; ++Pass)
	{
		// World geometry (not pawns: those are tested against their rewound capsules below).
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BharatBullet), false);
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

		UBharatLagCompensationComponent* Target = nullptr;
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
			const bharat::rules::FBodyHit Body = bharat::rules::ClassifyBodyHit(HeightFrac, Lateral);
			const double DistanceM = Projectile.State.TravelledM + FVector::Dist(BharatCombat::FromVec(Projectile.State.Position) * 100.0, HitCm) / 100.0;
			UBharatCombatComponent::ApplyFirearmHit(Projectile.Shooter.Get(), Cast<APawn>(Target->GetOwner()), Projectile.WeaponId, Projectile.Stats,
				DistanceM, Body.Region, Body.bLeft, Projectile.DamageScale, HitCm);
			return false; // bodies stop bullets in this design: no over-penetration through people
		}
		if (!bWorldHit)
		{
			break;
		}
		// A surface: pass through when the material is thin enough for the bullet's remaining steel-equivalent.
		const double Material = BharatCombat::MaterialMm(BharatCombat::GetCombatRules(this), GetMaterialId(WorldHit.GetComponent(), WorldHit));
		if (Material < 0.0)
		{
			return false;
		}
		const bharat::rules::FPenetration Pen = bharat::rules::Penetrate(Projectile.RemainingPenetrationMm, Projectile.Stats.PenetrationMmSteel, Material);
		if (!Pen.bPassesThrough)
		{
			return false;
		}
		// Find the exit: trace back from a little way inside towards the entry against the same component.
		const FVector Dir = (ToCm - FromCm).GetSafeNormal();
		const float ExitSearch = FBharatTuning::Get(this, TEXT("combat.max_exit_search_cm"));
		FHitResult ExitHit;
		const FVector Inside = WorldHit.ImpactPoint + Dir * ExitSearch;
		FVector ExitPoint = Inside;
		if (WorldHit.GetComponent() && WorldHit.GetComponent()->LineTraceComponent(ExitHit, Inside, WorldHit.ImpactPoint, FCollisionQueryParams(SCENE_QUERY_STAT(BharatBulletExit), false)))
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
