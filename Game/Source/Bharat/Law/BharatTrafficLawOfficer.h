// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"

#include "BharatTrafficLawOfficer.generated.h"

class ABharatVehiclePawn;
class UCapsuleComponent;
class USkeletalMeshComponent;

/** What the animation blueprint plays. */
UENUM(BlueprintType)
enum class EBharatTrafficOfficerPose : uint8
{
	Directing,
	StopSign,
	CheckingPapers
};

/**
 * An NPC traffic officer at a junction. It counts as a police witness (UBharatLawSubsystem), waves offenders and the odd
 * random vehicle to the side, and reads papers when the driver stops. Driving on after being waved down in full view
 * is another traffic offence. Uniform and insignia are fictional (CLAUDE.md, legal rules).
 */
UCLASS()
class BHARAT_API ABharatTrafficLawOfficer : public APawn
{
	GENERATED_BODY()

public:
	ABharatTrafficLawOfficer();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Server: signals this vehicle to stop. One at a time. */
	void FlagDown(ABharatVehiclePawn* Vehicle);

	UFUNCTION(BlueprintPure, Category = "Bharat|Law")
	EBharatTrafficOfficerPose GetPose() const { return Pose; }

	/** Share of passing player vehicles stopped for a random check of papers. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bharat|Law", meta = (ClampMin = "0", ClampMax = "1"))
	float RandomCheckChance = 0.15f;

private:
	void SetPose(EBharatTrafficOfficerPose NewPose);

	UPROPERTY(VisibleAnywhere, Category = "Bharat|Law")
	TObjectPtr<UCapsuleComponent> Capsule;

	UPROPERTY(VisibleAnywhere, Category = "Bharat|Law")
	TObjectPtr<USkeletalMeshComponent> Mesh;

	UPROPERTY(Replicated)
	EBharatTrafficOfficerPose Pose = EBharatTrafficOfficerPose::Directing;

	TWeakObjectPtr<ABharatVehiclePawn> Stopped;
	double StopDeadline = 0.0;
	double PoseUntil = 0.0;
	/** Vehicles already considered for a random check, with when they may be picked again. */
	TMap<TWeakObjectPtr<ABharatVehiclePawn>, double> Considered;
};
