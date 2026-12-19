// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "DabdabaTrafficCamera.generated.h"

class ADabdabaVehiclePawn;
class UBoxComponent;
class UStaticMeshComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FDabdabaCameraFlash);

/** A junction camera. The server asks it what it can see; offences in its view become e-challans. Its +X is the lens. */
UCLASS()
class DABDABA_API ADabdabaTrafficCamera : public AActor
{
	GENERATED_BODY()

public:
	ADabdabaTrafficCamera();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** In range, inside the field of view, and nothing in between. */
	bool CanSee(const ADabdabaVehiclePawn& Vehicle) const;

	/** Geometry only. A field of view of 360 sees all round. */
	static bool IsInView(const FTransform& Camera, const FVector& Target, double RangeCm, double FovDegrees);

	/** Server: everybody nearby sees the flash. */
	void Flash();

	/** Blueprint plays the light and the shutter sound. */
	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Law")
	FDabdabaCameraFlash OnFlash;

	/** 0 uses camera_range_m of the traffic settings. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|Law")
	float RangeOverrideM = 0.f;

private:
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastFlash();

	UPROPERTY(VisibleAnywhere, Category = "Dabdaba|Law")
	TObjectPtr<UStaticMeshComponent> Mesh;

	double LastFlashSeconds = -10.0;
};

/** A no-parking stretch drawn by hand, next to the ones the map pipeline exports. */
UCLASS()
class DABDABA_API ADabdabaTrafficLawNoParkingZone : public AActor
{
	GENERATED_BODY()

public:
	ADabdabaTrafficLawNoParkingZone();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	bool EncompassesPoint(const FVector& Point) const;

private:
	UPROPERTY(EditAnywhere, Category = "Dabdaba|Law")
	TObjectPtr<UBoxComponent> Box;
};
