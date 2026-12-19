// Copyright DABDABA. All rights reserved.

#include "World/DabdabaWorldTypes.h"

#include "Core/DabdabaContentSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"

DEFINE_LOG_CATEGORY(LogDabdabaTraffic);
DEFINE_LOG_CATEGORY(LogDabdabaCrowd);
DEFINE_LOG_CATEGORY(LogDabdabaWeather);
DEFINE_LOG_CATEGORY(LogDabdabaZones);
DEFINE_LOG_CATEGORY(LogDabdabaTimeOfDay);

// traffic.json arrays (registration lines in Tools/DataBuild/tables.mjs are a shared-file request in docs/manual/WS-E.md).
DABDABA_REGISTER_CONTENT_TABLE("TrafficSettings", FDabdabaTrafficSettingsRow, "TrafficSettings.json");
DABDABA_REGISTER_CONTENT_TABLE("TrafficSignalPlans", FDabdabaSignalPlanRow, "TrafficSignalPlans.json");
DABDABA_REGISTER_CONTENT_TABLE("TrafficHourlyDensity", FDabdabaHourlyDensityRow, "TrafficHourlyDensity.json");
DABDABA_REGISTER_CONTENT_TABLE("TrafficZones", FDabdabaTrafficZoneRow, "TrafficZones.json");
DABDABA_REGISTER_CONTENT_TABLE("TrafficNpcMix", FDabdabaNpcVehicleMixRow, "TrafficNpcMix.json");
DABDABA_REGISTER_CONTENT_TABLE("WeatherClimate", FDabdabaClimateRow, "WeatherClimate.json");
// zones.json is written by WS-B; World owns the row struct (CONTRACTS section 2).
DABDABA_REGISTER_CONTENT_TABLE("Zones", FDabdabaZoneRow, "Zones.json");

EDabdabaZone FDabdabaWorldStatics::ZoneFromId(const FString& Id)
{
	const FString Compact = Id.Replace(TEXT("_"), TEXT("")).Replace(TEXT(" "), TEXT(""));
	const UEnum* Enum = StaticEnum<EDabdabaZone>();
	for (int32 Index = 0; Index < Enum->NumEnums() - 1; ++Index)
	{
		if (Enum->GetNameStringByIndex(Index).Equals(Compact, ESearchCase::IgnoreCase))
		{
			return static_cast<EDabdabaZone>(Enum->GetValueByIndex(Index));
		}
	}
	return EDabdabaZone::None;
}

FName FDabdabaWorldStatics::ZoneToId(EDabdabaZone Zone)
{
	if (Zone == EDabdabaZone::None)
	{
		return NAME_None;
	}
	// PascalCase enum name -> snake_case id.
	const FString Name = StaticEnum<EDabdabaZone>()->GetNameStringByValue(static_cast<int64>(Zone));
	FString Out;
	for (int32 Index = 0; Index < Name.Len(); ++Index)
	{
		const TCHAR Char = Name[Index];
		if (FChar::IsUpper(Char) && Index > 0)
		{
			Out.AppendChar(TEXT('_'));
		}
		Out.AppendChar(FChar::ToLower(Char));
	}
	return FName(*Out);
}

dabdaba::rules::FClimateTable FDabdabaWorldStatics::ClimateFromTable(const UDataTable* Table)
{
	// Mumbai normals: used for any month the table lacks, so a half-written table never stops the weather.
	static const float Defaults[12][7] = {
		{0.00f, 0.20f, 19, 31, 0.60f, 0.55f, 0.00f}, {0.01f, 0.20f, 20, 32, 0.60f, 0.50f, 0.00f},
		{0.01f, 0.20f, 23, 33, 0.65f, 0.35f, 0.00f}, {0.02f, 0.25f, 25, 33, 0.70f, 0.30f, 0.05f},
		{0.06f, 0.35f, 27, 34, 0.72f, 0.35f, 0.20f}, {0.55f, 0.60f, 26, 32, 0.82f, 0.15f, 0.25f},
		{0.75f, 0.70f, 25, 30, 0.86f, 0.10f, 0.15f}, {0.70f, 0.60f, 25, 30, 0.85f, 0.10f, 0.10f},
		{0.50f, 0.50f, 25, 31, 0.82f, 0.15f, 0.20f}, {0.15f, 0.40f, 24, 33, 0.75f, 0.25f, 0.20f},
		{0.04f, 0.30f, 22, 34, 0.65f, 0.45f, 0.05f}, {0.01f, 0.20f, 20, 32, 0.60f, 0.55f, 0.00f}};
	dabdaba::rules::FClimateTable Climate{};
	for (int32 Index = 0; Index < 12; ++Index)
	{
		const float* D = Defaults[Index];
		Climate[static_cast<size_t>(Index)] = {D[0], D[1], D[2], D[3], D[4], D[5], D[6]};
	}
	if (Table)
	{
		Table->ForeachRow<FDabdabaClimateRow>(TEXT("ClimateFromTable"), [&Climate](const FName&, const FDabdabaClimateRow& Row)
		{
			if (Row.Month >= 1 && Row.Month <= 12)
			{
				Climate[static_cast<size_t>(Row.Month - 1)] = {Row.RainChance, Row.RainIntensityMean, Row.TempMinC, Row.TempMaxC, Row.Humidity, Row.Haze, Row.ThunderChance};
			}
		});
	}
	return Climate;
}

const FDabdabaTrafficSettingsRow& FDabdabaWorldStatics::GetSettings(const UObject* WorldContext)
{
	static const FDabdabaTrafficSettingsRow Defaults;
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	const UDabdabaContentSubsystem* Content = GameInstance ? GameInstance->GetSubsystem<UDabdabaContentSubsystem>() : nullptr;
	if (const UDataTable* Table = Content ? Content->GetTable(DabdabaWorldTables::Settings) : nullptr)
	{
		if (const FDabdabaTrafficSettingsRow* Row = Table->FindRow<FDabdabaTrafficSettingsRow>(TEXT("default"), TEXT("GetSettings"), false))
		{
			return *Row;
		}
	}
	static bool bWarned = false;
	if (!bWarned)
	{
		bWarned = true;
		UE_LOG(LogDabdabaTraffic, Warning, TEXT("TrafficSettings table missing; using built-in defaults (run Tools/DataBuild/build.mjs)."));
	}
	return Defaults;
}
