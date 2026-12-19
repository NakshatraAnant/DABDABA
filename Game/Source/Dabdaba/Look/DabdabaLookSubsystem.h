// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/DabdabaTypes.h"
#include "Look/DabdabaLookTypes.h"
#include "Rules/LookRules.h"
#include "Subsystems/WorldSubsystem.h"

#include "DabdabaLookSubsystem.generated.h"

class ADabdabaLookEffects;
class APostProcessVolume;
class UCameraComponent;
class ULevel;
class UMaterialInterface;
class UMaterialParameterCollection;
class UTexture;

/**
 * How the world looks now (docs/07_Look_bible.md): blends the light presets from the sun's height, the season and the
 * weather, or uses a history chapter's own look; drives the colour grade, the fog and light values, the wind and the
 * shared material parameters; and reads every look switch for the phone's graphics tier.
 *
 * Everything comes from the server clock and the world seed, so all phones see the same light and wind. A dedicated
 * server has the subsystem too, because a chapter's weather also changes tyre grip.
 */
UCLASS()
class DABDABA_API UDabdabaLookSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Made by Game/Content/Python/dabdaba_look_setup.py. Optional: without it only materials miss out. */
	static constexpr const TCHAR* CollectionPath = TEXT("/Game/World/Look/MPC_Look.MPC_Look");

	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	static UDabdabaLookSubsystem* Get(const UObject* WorldContext);

	/** Replaces Mumbai's place, date and weather. Call it on the server and on every client. */
	void SetScene(const FDabdabaLookScene& InScene);
	void ClearScene();
	/** A history chapter in its own time, or its site as it is today. */
	void SetHistoryScene(FName HistoryMission, bool bToday);

	/** The value of a look switch for this phone's tier (look.json, features). */
	float Feature(FName Id) const;
	static float FeatureFor(const FDabdabaLookFeatureRow& Row, int32 TierIndex);

	const FDabdabaLookGrade& GetGrade() const { return Grade; }
	dabdaba::rules::FWind GetWind() const { return Wind; }
	/** The sun now, at this place unless a scene says otherwise. */
	dabdaba::rules::FSolarPosition GetSun(int64 ServerUnixSeconds, double LatitudeDeg, double LongitudeDeg) const;
	double GetSunElevationDeg() const { return Sun.ElevationDeg; }
	/** Baked lighting is being tried instead of the moving sun and sky (dabdaba.Look.GlobalLight 1). */
	static bool UsesBakedLight();

	/** Phone camera defaults for a player camera. */
	static void SetUpCamera(UCameraComponent* Camera, bool bInVehicle);

	/** Blend of the preset rows. Public for tests. */
	static FDabdabaLookGrade Blend(const TArray<const FDabdabaLookPresetRow*>& Presets, const dabdaba::rules::FLookWeights& Weights);

	/** Brings the light to its target at once. */
	void Settle();

	/** Detail level 1 to 3 from a "Clutter.<n>" tag, 0 for anything else. */
	static int32 ClutterLevel(const AActor& Actor);

private:
	void UpdateTarget();
	void Apply();
	void PushToMaterials() const;
	/** Clutter for this tier, and the chapter's surfaces on actors tagged "Surface.<slot>". */
	void DressLevel(ULevel* Level) const;
	void DressWorld() const;
	void HandleLevelAdded(ULevel* Level, UWorld* InWorld);
	UFUNCTION() void HandleTierChanged(EDabdabaGraphicsTier Tier);

	TArray<const FDabdabaLookPresetRow*> Presets;
	const FDabdabaLookCameraRow* Camera = nullptr;
	TOptional<FDabdabaLookScene> Scene;
	FDabdabaLookGrade Grade;
	FDabdabaLookGrade Target;
	FString TargetLut;
	float LutStrength = 0.f;
	dabdaba::rules::FWind Wind;
	dabdaba::rules::FSolarPosition Sun;
	bool bMorning = true;
	float SecondsSinceTarget = 0.f;
	FDelegateHandle LevelAddedHandle;

	UPROPERTY(Transient) TObjectPtr<const UDabdabaEraLook> Era;
	UPROPERTY(Transient) TObjectPtr<APostProcessVolume> Volume;
	UPROPERTY(Transient) TObjectPtr<ADabdabaLookEffects> Effects;
	UPROPERTY(Transient) TObjectPtr<UMaterialParameterCollection> Collection;
	UPROPERTY(Transient) TMap<FString, TObjectPtr<UTexture>> Luts;
};
