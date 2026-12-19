// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"
#include "Rules/WeatherRules.h"

#include "DabdabaTimeOfDay.generated.h"

class ADirectionalLight;
class AExponentialHeightFog;
class ASkyLight;

/**
 * Drives the sun from the game clock: a physical sun at Mumbai's real latitude and longitude, so sunrise, sunset and
 * shadow angles change through the year (docs/04_Art_and_UI.md). Runs on clients only; the dedicated server has no
 * lights. Also dims a moon light at night, thickens fog with the weather's haze and re-captures the sky light now
 * and then (High and Ultra; Standard uses a baked sky light).
 */
UCLASS(ClassGroup = (Dabdaba), meta = (BlueprintSpawnableComponent))
class DABDABA_API UDabdabaTimeOfDayComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDabdabaTimeOfDayComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dabdaba|TimeOfDay")
	TObjectPtr<ADirectionalLight> Sun;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dabdaba|TimeOfDay")
	TObjectPtr<ADirectionalLight> Moon;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dabdaba|TimeOfDay")
	TObjectPtr<ASkyLight> SkyLight;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dabdaba|TimeOfDay")
	TObjectPtr<AExponentialHeightFog> Fog;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dabdaba|TimeOfDay")
	double LatitudeDeg = dabdaba::rules::MumbaiLatitudeDeg;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dabdaba|TimeOfDay")
	double LongitudeDeg = dabdaba::rules::MumbaiLongitudeDeg;

	/** Yaw (degrees) of true north in world space. The map pipeline projects with +X east and +Y south: north is -90. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dabdaba|TimeOfDay")
	float NorthYawDegrees = -90.f;

	/** Sun illuminance (lux) at full height; mobile exposure is tuned for this value. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dabdaba|TimeOfDay")
	float NoonSunLux = 10.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dabdaba|TimeOfDay")
	float MoonLux = 0.12f;

	/** Fog density at haze 0 and haze 1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dabdaba|TimeOfDay")
	FVector2D FogDensityRange = FVector2D(0.005, 0.06);

	/** Seconds between sky light re-captures (0 = never; Standard tier keeps a baked sky). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dabdaba|TimeOfDay")
	float SkyRecaptureSeconds = 30.f;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|TimeOfDay")
	float GetSunElevationDeg() const { return static_cast<float>(LastSun.ElevationDeg); }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|TimeOfDay")
	float GetSunAzimuthDeg() const { return static_cast<float>(LastSun.AzimuthDeg); }

	/** Applies the lighting for a server time now (tests, the debug command). */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|TimeOfDay")
	void ApplyForServerTime(int64 ServerUnixSeconds);

	/** Light rotation for a sun position: pitch down by the elevation, pointing away from the sun's azimuth. */
	static FRotator SunRotation(const dabdaba::rules::FSolarPosition& Sun, float NorthYawDegrees);

	/** Colour temperature (K) of sunlight at an elevation: warm near the horizon, neutral high up. */
	static float SunTemperatureK(double ElevationDeg);

	/** Fraction 0..1 of full daylight: 0 below -6 degrees (end of civil twilight), 1 above 15 degrees. */
	static float DaylightFactor(double ElevationDeg);

private:
	dabdaba::rules::FSolarPosition LastSun;
	float SecondsSinceApply = 0.f;
	float SecondsSinceCapture = 0.f;
};

/** Level actor that carries the time-of-day component (drop one in the city map and assign the lights). */
UCLASS()
class DABDABA_API ADabdabaTimeOfDayActor : public AActor
{
	GENERATED_BODY()

public:
	ADabdabaTimeOfDayActor();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dabdaba|TimeOfDay")
	TObjectPtr<UDabdabaTimeOfDayComponent> TimeOfDay;
};
