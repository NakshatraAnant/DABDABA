// Copyright [Working title]. All rights reserved.
//
// Row structs for the World tables (data/tables/traffic.json, zones.json) and small shared World types.
// Column names follow the generated row format in docs/dev/CONTRACTS.md section 2 (snake_case -> PascalCase).

#pragma once

#include "CoreMinimal.h"
#include "Core/BharatTypes.h"
#include "Engine/DataTable.h"
#include "Rules/TrafficRules.h"
#include "Rules/WeatherRules.h"

#include "BharatWorldTypes.generated.h"

BHARAT_API DECLARE_LOG_CATEGORY_EXTERN(LogBharatTraffic, Log, All);
BHARAT_API DECLARE_LOG_CATEGORY_EXTERN(LogBharatCrowd, Log, All);
BHARAT_API DECLARE_LOG_CATEGORY_EXTERN(LogBharatWeather, Log, All);
BHARAT_API DECLARE_LOG_CATEGORY_EXTERN(LogBharatZones, Log, All);
BHARAT_API DECLARE_LOG_CATEGORY_EXTERN(LogBharatTimeOfDay, Log, All);

/** Table ids registered by World/ (see BharatWorldTypes.cpp). */
namespace BharatWorldTables
{
	inline const FName Settings(TEXT("TrafficSettings"));
	inline const FName SignalPlans(TEXT("TrafficSignalPlans"));
	inline const FName HourlyDensity(TEXT("TrafficHourlyDensity"));
	inline const FName Zones(TEXT("TrafficZones"));
	inline const FName NpcMix(TEXT("TrafficNpcMix"));
	inline const FName Climate(TEXT("WeatherClimate"));
	inline const FName MapZones(TEXT("Zones"));
}

/** traffic.json settings (one row, id "default"). Every traffic, law and weather tunable lives here. */
USTRUCT(BlueprintType)
struct BHARAT_API FBharatTrafficSettingsRow : public FTableRowBase
{
	GENERATED_BODY()


	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Data") FString Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traffic") float TileSizeM = 256.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traffic") int32 EpochSeconds = 600;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traffic") int64 WorldSeed = 20261215;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traffic") int32 ActiveRadiusTiles = 2;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traffic") float CarsPerTile = 10.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traffic") float PedestriansPerTile = 14.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traffic") int32 RushMorningStart = 8;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traffic") int32 RushMorningEnd = 11;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traffic") int32 RushEveningStart = 17;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traffic") int32 RushEveningEnd = 21;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Law") float DefaultCitySpeedKmh = 50.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Law") float HighwaySpeedKmh = 80.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Law") float SpeedToleranceKmh = 5.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Law") float OverspeedMinSeconds = 2.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Law") float AmberComfortDecelMs2 = 2.5f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Law") float ChallanCooldownS = 600.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Law") float CameraRangeM = 60.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Law") float CameraFovDeg = 70.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Law") float PoliceWitnessRangeM = 40.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Law") float NoParkingMinS = 60.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Law") float WrongWayMinDistanceM = 15.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traffic") float PromotionRadiusM = 15.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traffic") int32 PromotionPerMinute = 3;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traffic") int32 MaxAgentsPerTile = 64;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traffic") float PromotedLifetimeS = 180.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traffic") float HornRadiusM = 25.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Law") float DocumentCacheS = 300.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicles") float AdFuelTopupUnits = 2.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Law") float LawTickHz = 5.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weather") int32 WeatherCellSeconds = 600;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weather") int32 WeatherSpellCells = 3;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weather") float WeatherDrainageM = 0.15f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traffic") float NpcDesiredSpeedFactor = 0.85f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traffic") float PedestrianWalkSpeedMs = 1.3f;

	bharat::rules::FRushHours ToRushHours() const
	{
		bharat::rules::FRushHours Rush;
		Rush.MorningStart = RushMorningStart;
		Rush.MorningEnd = RushMorningEnd;
		Rush.EveningStart = RushEveningStart;
		Rush.EveningEnd = RushEveningEnd;
		return Rush;
	}
};

/** traffic.json signal_plans. A plan id with "_rush" appended is used during rush hours when it exists. */
USTRUCT(BlueprintType)
struct BHARAT_API FBharatSignalPlanRow : public FTableRowBase
{
	GENERATED_BODY()


	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Data") FString Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Signals") TArray<int32> GreenS;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Signals") int32 AmberS = 3;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Signals") int32 AllRedS = 2;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Signals") int32 PedestrianS = 0;

	bharat::rules::FSignalPlan ToPlan() const
	{
		bharat::rules::FSignalPlan Plan;
		for (int32 Green : GreenS)
		{
			Plan.GreenSeconds.push_back(Green);
		}
		Plan.AmberSeconds = AmberS;
		Plan.AllRedSeconds = AllRedS;
		Plan.PedestrianSeconds = PedestrianS;
		return Plan;
	}
};

/** traffic.json hourly_density: demand factors per game hour (rush hours are the peaks). */
USTRUCT(BlueprintType)
struct BHARAT_API FBharatHourlyDensityRow : public FTableRowBase
{
	GENERATED_BODY()


	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Data") FString Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traffic") int32 Hour = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traffic") float Cars = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traffic") float Pedestrians = 1.f;
};

/** traffic.json zone_traffic: speed limit, density and flooding per zone (row name = zone id). */
USTRUCT(BlueprintType)
struct BHARAT_API FBharatTrafficZoneRow : public FTableRowBase
{
	GENERATED_BODY()


	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Data") FString Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traffic") float SpeedLimitKmh = 50.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traffic") float CarFactor = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traffic") float PedestrianFactor = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weather") bool bLowLying = false;
	/** World Z (metres) of the drains of low streets in this zone; water rises above it in heavy rain. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weather") float FloodDatumM = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traffic") FName Surface = TEXT("tar");
};

/** traffic.json npc_vehicle_mix: which vehicle rows ambient traffic uses, by weight (row name = vehicle id). */
USTRUCT(BlueprintType)
struct BHARAT_API FBharatNpcVehicleMixRow : public FTableRowBase
{
	GENERATED_BODY()


	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Data") FString Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traffic") float Weight = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traffic") bool bTwoWheeler = false;
};

/** traffic.json climate: Mumbai monthly normals. */
USTRUCT(BlueprintType)
struct BHARAT_API FBharatClimateRow : public FTableRowBase
{
	GENERATED_BODY()


	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Data") FString Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weather") int32 Month = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weather") float RainChance = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weather") float RainIntensityMean = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weather") float TempMinC = 20.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weather") float TempMaxC = 30.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weather") float Humidity = 0.6f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weather") float Haze = 0.2f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weather") float ThunderChance = 0.f;
};

/**
 * zones.json (written by WS-B's map pipeline, read here). Expected source row:
 * { "id": "bazaar_lanes", "name": "Bazaar Lanes", "polygon": [[x_m, y_m], ...] } in world metres.
 * The polygon is optional: placed ABharatZoneVolume actors take precedence.
 */
USTRUCT(BlueprintType)
struct BHARAT_API FBharatZoneRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Zone") FString Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Zone") FText DisplayName;
	/** [[x, y], ...] in world metres, as JSON text (lists of lists are written as <Field>Json). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Zone") FString PolygonJson;
	/** Alternative flat form [x0, y0, x1, y1, ...]. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Zone") TArray<float> Polygon;
};

/** Helpers shared by World/, Vehicles/ and Law/. */
struct BHARAT_API FBharatWorldStatics
{
	/** "bazaar_lanes" -> EBharatZone::BazaarLanes (matches the enum name with underscores removed). */
	static EBharatZone ZoneFromId(const FString& Id);
	/** EBharatZone::BazaarLanes -> "bazaar_lanes". */
	static FName ZoneToId(EBharatZone Zone);
	/** Climate table converted for the rules, falling back to Mumbai normals for missing months. */
	static bharat::rules::FClimateTable ClimateFromTable(const UDataTable* Table);
	/** Settings row, or the struct defaults when the table is missing (logged once). */
	static const FBharatTrafficSettingsRow& GetSettings(const UObject* WorldContext);
	/** World position (cm) to metres on the ground plane used by tiles. */
	static FVector2D ToMetres2D(const FVector& WorldCm) { return FVector2D(WorldCm.X / 100.0, WorldCm.Y / 100.0); }
};
