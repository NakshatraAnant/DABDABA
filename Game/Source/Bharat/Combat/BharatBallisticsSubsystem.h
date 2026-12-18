// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Rules/CombatRules.h"
#include "Subsystems/WorldSubsystem.h"

#include "BharatBallisticsSubsystem.generated.h"

class UBharatLagCompensationComponent;
class UPrimitiveComponent;

/** One bullet (or pellet) in flight on the server. */
struct FBharatProjectile
{
	TWeakObjectPtr<APawn> Shooter;
	FName WeaponId;
	bharat::rules::FFirearmStats Stats;
	bharat::rules::FProjectile State;
	/** Server time the shooter saw the world at (already clamped to 250 ms of rewind). */
	double ViewTimeS = 0.0;
	double RemainingPenetrationMm = 0.0;
	double DamageScale = 1.0;
	TArray<TWeakObjectPtr<AActor>> AlreadyHit;
};

/**
 * Server ballistics (docs/02_Technical_design.md "Combat"): bullets travel at muzzle velocity, drop with gravity, lose
 * damage with distance and pass through thin materials (weapons.json materials) with less damage. Characters are hit
 * where they stood at the shooter's view time (lag compensation, at most 250 ms). Steps all bullets once per tick.
 */
UCLASS()
class BHARAT_API UBharatBallisticsSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override { return Projectiles.Num() > 0; }

	/** Launches a projectile from MuzzleM (metres) along Direction. Server only. */
	void Launch(APawn* Shooter, FName WeaponId, const bharat::rules::FFirearmStats& Stats, const FVector& MuzzleCm, const FVector& Direction, double ViewTimeS);

	/** Steps every projectile by DeltaS (Tick calls this in fixed sub-steps; tests call it directly). */
	void Step(double DeltaS);

	int32 NumInFlight() const { return Projectiles.Num(); }

	void RegisterTarget(UBharatLagCompensationComponent* Target);
	void UnregisterTarget(UBharatLagCompensationComponent* Target);

	/** Penetration material id of a component: tag "Penetration.<id>" or a physical material named "PM_<id>". */
	static FString GetMaterialId(const UPrimitiveComponent* Component, const FHitResult& Hit);

private:
	/** Steps one projectile; returns false when it is spent. */
	bool StepOne(FBharatProjectile& Projectile, double DeltaS);
	/** Nearest character capsule hit along the segment, at rewound positions. */
	bool FindCharacterHit(const FBharatProjectile& Projectile, const FVector& FromCm, const FVector& ToCm, double TimeAlongS,
		UBharatLagCompensationComponent*& OutTarget, double& OutT, FVector& OutCapsuleCenter) const;

	TArray<FBharatProjectile> Projectiles;
	TArray<TWeakObjectPtr<UBharatLagCompensationComponent>> Targets;
	double Accumulator = 0.0;
};
