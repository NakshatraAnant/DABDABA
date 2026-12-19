// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "DabdabaCctvCamera.generated.h"

class UStaticMeshComponent;

/**
 * A CCTV camera on a main road or inside a shop (docs/01_Game_design.md "Evidence"). When a crime happens in its view
 * cone it records a clip's metadata for the case, and while a wanted player is in view their FIR does not clear.
 * Place them in the level; give shop cameras their ShopId. Server-side logic; the mesh is set in a Blueprint child.
 */
UCLASS(Blueprintable)
class DABDABA_API ADabdabaCctvCamera : public AActor
{
	GENERATED_BODY()

public:
	ADabdabaCctvCamera();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** In range, inside the cone and with a clear line of sight. Ignore is the actor being looked at. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Evidence")
	bool CanSee(const FVector& Point, const AActor* Ignore) const;

	/** Pure cone-and-range test without the trace, for tests and the editor. */
	static bool IsInViewCone(const FTransform& CameraTransform, const FVector& Point, float RangeCm, float HalfFovDeg);

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Evidence")
	FString GetCameraId() const;

	/** Disabled cameras (shot out, switched off by an event) record nothing. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Dabdaba|Evidence")
	void SetWorking(bool bInWorking) { bWorking = bInWorking; }

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|Evidence", meta = (ClampMin = "1"))
	float RangeM = 40.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|Evidence", meta = (ClampMin = "5", ClampMax = "180"))
	float HalfFovDeg = 45.f;

	/** Shop this camera belongs to, empty for street cameras. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|Evidence")
	FName ShopId;

	/** Stable id for evidence; defaults to the actor name. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|Evidence")
	FString CameraIdOverride;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dabdaba|Evidence")
	TObjectPtr<UStaticMeshComponent> Mesh;

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|Evidence")
	bool bWorking = true;
};
