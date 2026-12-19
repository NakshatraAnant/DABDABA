// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Rules/CombatRules.h"
#include "Subsystems/WorldSubsystem.h"

#include "DabdabaBallisticsSubsystem.generated.h"

class UDabdabaLagCompensationComponent;
class UPrimitiveComponent;

/** One bullet (or pellet) in flight on the server. */
struct FDabdabaProjectile
{
	TWeakObjectPtr<APawn> Shooter;
	FName WeaponId;
	dabdaba::rules::FFirearmStats Stats;
	dabdaba::rules::FProjectile State;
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
class DABDABA_API UDabdabaBallisticsSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override { return Projectiles.Num() > 0; }

	/** Launches a projectile from MuzzleM (metres) along Direction. Server only. */
	void Launch(APawn* Shooter, FName WeaponId, const dabdaba::rules::FFirearmStats& Stats, const FVector& MuzzleCm, const FVector& Direction, double ViewTimeS);

	/** Steps every projectile by DeltaS (Tick calls this in fixed sub-steps; tests call it directly). */
	void Step(double DeltaS);

	int32 NumInFlight() const { return Projectiles.Num(); }

	void RegisterTarget(UDabdabaLagCompensationComponent* Target);
	void UnregisterTarget(UDabdabaLagCompensationComponent* Target);

	/** Penetration material id of a component: tag "Penetration.<id>" or a physical material named "PM_<id>". */
	static FString GetMaterialId(const UPrimitiveComponent* Component, const FHitResult& Hit);

private:
	/** Steps one projectile; returns false when it is spent. */
	bool StepOne(FDabdabaProjectile& Projectile, double DeltaS);
	/** Nearest character capsule hit along the segment, at rewound positions. */
	bool FindCharacterHit(const FDabdabaProjectile& Projectile, const FVector& FromCm, const FVector& ToCm, double TimeAlongS,
		UDabdabaLagCompensationComponent*& OutTarget, double& OutT, FVector& OutCapsuleCenter) const;

	TArray<FDabdabaProjectile> Projectiles;
	TArray<TWeakObjectPtr<UDabdabaLagCompensationComponent>> Targets;
	double Accumulator = 0.0;
};
