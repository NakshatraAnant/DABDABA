// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/BharatTimeSubsystem.h"
#include "Rules/WeatherRules.h"
#include "Subsystems/WorldSubsystem.h"

#include "BharatWeatherSubsystem.generated.h"

class UMaterialParameterCollection;

/** Weather snapshot for Blueprints and the HUD ("Rain · 29°C"). */
USTRUCT(BlueprintType)
struct BHARAT_API FBharatWeatherState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Weather") float RainIntensity = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Weather") float TemperatureC = 25.f;
	UPROPERTY(BlueprintReadOnly, Category = "Weather") float Humidity = 0.6f;
	UPROPERTY(BlueprintReadOnly, Category = "Weather") float Haze = 0.2f;
	UPROPERTY(BlueprintReadOnly, Category = "Weather") bool bThunder = false;
	UPROPERTY(BlueprintReadOnly, Category = "Weather") float Wetness = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Weather") float PuddleDepthM = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Weather") float FloodLevelM = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Weather") EBharatSeason Season = EBharatSeason::DryWinter;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBharatWeatherChanged, const FBharatWeatherState&, State);

/**
 * Weather from the real IST season (docs/04_Art_and_UI.md): a pure function of the server clock and the world seed
 * (BharatRules WeatherRules), so the server and every phone agree on rain, wet roads and flooding without
 * replication. Clients push the state into the material parameter collection MPC_Weather for rain, wetness and puddles.
 */
UCLASS()
class BHARAT_API UBharatWeatherSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Material parameter collection the art team creates (docs/manual/WS-E.md). Optional. */
	static constexpr const TCHAR* WeatherCollectionPath = TEXT("/Game/World/Weather/MPC_Weather.MPC_Weather");

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	UFUNCTION(BlueprintPure, Category = "Bharat|Weather")
	bool IsRaining() const { return State.RainIntensity > 0.05f; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Weather")
	float GetRainIntensity() const { return State.RainIntensity; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Weather")
	float GetTemperatureC() const { return State.TemperatureC; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Weather")
	float GetHumidity() const { return State.Humidity; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Weather")
	float GetHaze() const { return State.Haze; }

	/** Road wetness 0..1 (vehicles read it for tyre grip). */
	UFUNCTION(BlueprintPure, Category = "Bharat|Weather")
	float GetWetness() const { return State.Wetness; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Weather")
	float GetPuddleDepthM() const { return State.PuddleDepthM; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Weather")
	EBharatSeason GetSeason() const { return State.Season; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Weather")
	const FBharatWeatherState& GetState() const { return State; }

	/**
	 * Standing water (m) at a location: low-lying streets of a zone flood above the zone's flood datum in heavy rain;
	 * anywhere else only puddles.
	 */
	UFUNCTION(BlueprintPure, Category = "Bharat|Weather")
	float GetWaterDepthAt(const FVector& Location) const;

	/** True when a vehicle with this wading depth stalls at this location (monsoon waterlogging). */
	UFUNCTION(BlueprintPure, Category = "Bharat|Weather")
	bool ShouldStallVehicle(const FVector& Location, float WadingDepthM) const;

	/** HUD weather word: "Clear", "Haze", "Rain", "Heavy rain", "Thunderstorm". */
	UFUNCTION(BlueprintPure, Category = "Bharat|Weather")
	FText GetWeatherText() const;

	/** Weather at any server time, without changing the current state (tests, forecasts in the phone). */
	FBharatWeatherState SampleAt(int64 ServerUnixSeconds) const;

	/** Recomputes the state now (the debug command and tests call it after moving the clock). */
	void Refresh();

	/** Debug: forces rain intensity (negative clears the override). Local only. */
	void SetDebugRainOverride(float Intensity) { DebugRain = Intensity; Refresh(); }

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Weather")
	FBharatWeatherChanged OnWeatherChanged;

	static FBharatWeatherState FromSample(const bharat::rules::FWeatherSample& Sample);

private:
	void PushToMaterials();

	FBharatWeatherState State;
	bharat::rules::FClimateTable Climate{};
	bharat::rules::FWeatherConfig Config;
	uint64 WorldSeed = 0;
	float SecondsSinceUpdate = 0.f;
	float DebugRain = -1.f;
	int32 LastRainBand = -1;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialParameterCollection> WeatherCollection;
};
