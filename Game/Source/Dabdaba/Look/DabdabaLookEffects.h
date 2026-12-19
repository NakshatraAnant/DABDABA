// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "DabdabaLookEffects.generated.h"

class AWindDirectionalSource;
class UDabdabaLookSubsystem;
class UHierarchicalInstancedStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UNiagaraComponent;
class UPointLightComponent;
class UStaticMeshComponent;

/**
 * What the weather and the night add around the player's own camera: falling rain with splashes, standing water in low
 * streets, wind for cloth, and real light from the nearest street lamps. One per phone, made by UDabdabaLookSubsystem.
 */
UCLASS(NotPlaceable, Transient)
class DABDABA_API ADabdabaLookEffects : public AActor
{
	GENERATED_BODY()

public:
	/** Rain around the camera. User parameters: Rain 0..1, Scale 0..1, Splash 0 or 1, Wind (cm a second). */
	static constexpr const TCHAR* RainPath = TEXT("/Game/World/Weather/NS_Rain.NS_Rain");
	static constexpr const TCHAR* FloodMaterialPath = TEXT("/Game/World/Weather/M_FloodWater.M_FloodWater");

	ADabdabaLookEffects();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	/** Called by the look subsystem twice a second. */
	void Refresh(const UDabdabaLookSubsystem& Look);

	/** Sodium orange or white LED: each lamp keeps its own colour on every phone. */
	static FLinearColor LampColour(const FVector& Location);

private:
	void RefreshRain(const UDabdabaLookSubsystem& Look, const FVector& View);
	void RefreshFlood(const UDabdabaLookSubsystem& Look, const FVector& View);
	void RefreshWind(const UDabdabaLookSubsystem& Look);
	void RefreshLamps(const UDabdabaLookSubsystem& Look, const FVector& View);
	bool GetView(FVector& OutView) const;

	UPROPERTY(VisibleAnywhere, Category = "Dabdaba|Look") TObjectPtr<UNiagaraComponent> Rain;
	UPROPERTY(VisibleAnywhere, Category = "Dabdaba|Look") TObjectPtr<UStaticMeshComponent> Flood;
	UPROPERTY(Transient) TObjectPtr<AWindDirectionalSource> WindSource;
	UPROPERTY(Transient) TArray<TObjectPtr<UPointLightComponent>> Lamps;
	/** Instanced lamp posts of the loaded streets, looked up now and then. */
	TArray<TWeakObjectPtr<UInstancedStaticMeshComponent>> LampPosts;
	double NextLampSearch = 0.0;
};
