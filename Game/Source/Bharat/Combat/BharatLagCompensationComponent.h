// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Rules/CombatRules.h"

#include "BharatLagCompensationComponent.generated.h"

/**
 * Server-side history of where this character stood (docs/02_Technical_design.md "hit validation ... lag compensation
 * up to 250 ms"). Hit validation rewinds the target to the shooter's view time, clamped to 250 ms, and tests the shot
 * against the capsule there. Exists only on the server; costs one ring buffer of 64 samples per character.
 */
UCLASS(ClassGroup = (Bharat), meta = (BlueprintSpawnableComponent))
class BHARAT_API UBharatLagCompensationComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBharatLagCompensationComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Capsule centre at a server time (clamped to the history); false when there is no history yet. */
	bool GetRewoundCapsuleCenter(double ServerTimeS, FVector& OutCenter, float& OutYawDeg) const;

	/** Records the current position now (tick does this; tests call it with explicit times). */
	void RecordSample(double TimeS, const FVector& Location, float YawDeg);

	float GetCapsuleHalfHeight() const;
	float GetCapsuleRadius() const;

private:
	bharat::rules::FPositionHistory History;
};
