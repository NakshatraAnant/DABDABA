// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/DabdabaTimeSubsystem.h"
#include "Rules/WeatherRules.h"
#include "Subsystems/WorldSubsystem.h"

#include "DabdabaWeatherSubsystem.generated.h"

class UMaterialParameterCollection;

/** Weather snapshot for Blueprints and the HUD ("Rain · 29°C"). */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaWeatherState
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
	UPROPERTY(BlueprintReadOnly, Category = "Weather") EDabdabaSeason Season = EDabdabaSeason::DryWinter;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDabdabaWeatherChanged, const FDabdabaWeatherState&, State);

/**
 * Weather from the real IST season (docs/04_Art_and_UI.md): a pure function of the server clock and the world seed
 * (DabdabaRules WeatherRules), so the server and every phone agree on rain, wet roads and flooding without
 * replication. Clients push the state into the material parameter collection MPC_Weather for rain, wetness and puddles.
 */
UCLASS()
class DABDABA_API UDabdabaWeatherSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Material parameter collection the art team creates (docs/manual/WS-E.md). Optional. */
	static constexpr const TCHAR* WeatherCollectionPath = TEXT("/Game/World/Weather/MPC_Weather.MPC_Weather");

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Weather")
	bool IsRaining() const { return State.RainIntensity > 0.05f; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Weather")
	float GetRainIntensity() const { return State.RainIntensity; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Weather")
	float GetTemperatureC() const { return State.TemperatureC; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Weather")
	float GetHumidity() const { return State.Humidity; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Weather")
	float GetHaze() const { return State.Haze; }

	/** Road wetness 0..1 (vehicles read it for tyre grip). */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Weather")
	float GetWetness() const { return State.Wetness; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Weather")
	float GetPuddleDepthM() const { return State.PuddleDepthM; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Weather")
	EDabdabaSeason GetSeason() const { return State.Season; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Weather")
	const FDabdabaWeatherState& GetState() const { return State; }

	/**
	 * Standing water (m) at a location: low-lying streets of a zone flood above the zone's flood datum in heavy rain;
	 * anywhere else only puddles.
	 */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Weather")
	float GetWaterDepthAt(const FVector& Location) const;

	/** True when a vehicle with this wading depth stalls at this location (monsoon waterlogging). */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Weather")
	bool ShouldStallVehicle(const FVector& Location, float WadingDepthM) const;

	/** HUD weather word: "Clear", "Haze", "Rain", "Heavy rain", "Thunderstorm". */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Weather")
	FText GetWeatherText() const;

	/** Weather at any server time, without changing the current state (tests, forecasts in the phone). */
	FDabdabaWeatherState SampleAt(int64 ServerUnixSeconds) const;

	/** Recomputes the state now (the debug command and tests call it after moving the clock). */
	void Refresh();

	/** Debug: forces rain intensity (negative clears the override). Local only. */
	void SetDebugRainOverride(float Intensity) { DebugRain = Intensity; Refresh(); }

	/**
	 * Fixed weather for a history chapter or a photo-match shot: replaces the city's weather completely. The server and
	 * every client call it, so tyre grip and rain agree (UDabdabaLookSubsystem::SetScene).
	 */
	void SetSceneWeather(float Rain, float Haze, float Wet, int32 Month);
	void ClearSceneWeather();

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Weather")
	FDabdabaWeatherChanged OnWeatherChanged;

	static FDabdabaWeatherState FromSample(const dabdaba::rules::FWeatherSample& Sample);

private:
	void PushToMaterials();

	FDabdabaWeatherState State;
	TOptional<FDabdabaWeatherState> SceneState;
	dabdaba::rules::FClimateTable Climate{};
	dabdaba::rules::FWeatherConfig Config;
	uint64 WorldSeed = 0;
	float SecondsSinceUpdate = 0.f;
	float DebugRain = -1.f;
	int32 LastRainBand = -1;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialParameterCollection> WeatherCollection;
};
