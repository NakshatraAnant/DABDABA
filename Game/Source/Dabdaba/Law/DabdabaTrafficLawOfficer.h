// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"

#include "DabdabaTrafficLawOfficer.generated.h"

class ADabdabaVehiclePawn;
class UCapsuleComponent;
class USkeletalMeshComponent;

/** What the animation blueprint plays. */
UENUM(BlueprintType)
enum class EDabdabaTrafficOfficerPose : uint8
{
	Directing,
	StopSign,
	CheckingPapers
};

/**
 * An NPC traffic officer at a junction. It counts as a police witness (UDabdabaLawSubsystem), waves offenders and the odd
 * random vehicle to the side, and reads papers when the driver stops. Driving on after being waved down in full view
 * is another traffic offence. Uniform and insignia are fictional (CLAUDE.md, legal rules).
 */
UCLASS()
class DABDABA_API ADabdabaTrafficLawOfficer : public APawn
{
	GENERATED_BODY()

public:
	ADabdabaTrafficLawOfficer();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Server: signals this vehicle to stop. One at a time. */
	void FlagDown(ADabdabaVehiclePawn* Vehicle);

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Law")
	EDabdabaTrafficOfficerPose GetPose() const { return Pose; }

	/** Share of passing player vehicles stopped for a random check of papers. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|Law", meta = (ClampMin = "0", ClampMax = "1"))
	float RandomCheckChance = 0.15f;

private:
	void SetPose(EDabdabaTrafficOfficerPose NewPose);

	UPROPERTY(VisibleAnywhere, Category = "Dabdaba|Law")
	TObjectPtr<UCapsuleComponent> Capsule;

	UPROPERTY(VisibleAnywhere, Category = "Dabdaba|Law")
	TObjectPtr<USkeletalMeshComponent> Mesh;

	UPROPERTY(Replicated)
	EDabdabaTrafficOfficerPose Pose = EDabdabaTrafficOfficerPose::Directing;

	TWeakObjectPtr<ADabdabaVehiclePawn> Stopped;
	double StopDeadline = 0.0;
	double PoseUntil = 0.0;
	/** Vehicles already considered for a random check, with when they may be picked again. */
	TMap<TWeakObjectPtr<ADabdabaVehiclePawn>, double> Considered;
};
