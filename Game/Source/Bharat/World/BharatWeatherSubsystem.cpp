// Copyright [Working title]. All rights reserved.

#include "World/BharatWeatherSubsystem.h"

#include "Core/BharatContentSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/DateTime.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "World/BharatRoadGraphSubsystem.h"
#include "World/BharatWorldTypes.h"
#include "World/BharatZoneSubsystem.h"

#define LOCTEXT_NAMESPACE "BharatWeather"

void UBharatWeatherSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Climate = FBharatWorldStatics::ClimateFromTable(nullptr);
}

void UBharatWeatherSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	const UGameInstance* GameInstance = InWorld.GetGameInstance();
	const UBharatContentSubsystem* Content = GameInstance ? GameInstance->GetSubsystem<UBharatContentSubsystem>() : nullptr;
	Climate = FBharatWorldStatics::ClimateFromTable(Content ? Content->GetTable(BharatWorldTables::Climate) : nullptr);
	const FBharatTrafficSettingsRow& Settings = FBharatWorldStatics::GetSettings(this);
	Config.CellSeconds = FMath::Max(Settings.WeatherCellSeconds, 1);
	Config.CellsPerSpell = FMath::Max(Settings.WeatherSpellCells, 1);
	Config.DrainageM = Settings.WeatherDrainageM;
	// A different stream from traffic so rain and traffic patterns are independent.
	WorldSeed = static_cast<uint64>(Settings.WorldSeed) ^ 0x5745415448455200ull;
	if (InWorld.GetNetMode() != NM_DedicatedServer)
	{
		WeatherCollection = LoadObject<UMaterialParameterCollection>(nullptr, WeatherCollectionPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!WeatherCollection)
		{
			UE_LOG(LogBharatWeather, Log, TEXT("No %s yet; weather drives gameplay but not materials (docs/manual/WS-E.md)."), WeatherCollectionPath);
		}
	}
	Refresh();
}

TStatId UBharatWeatherSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UBharatWeatherSubsystem, STATGROUP_Tickables);
}

void UBharatWeatherSubsystem::Tick(float DeltaTime)
{
	SecondsSinceUpdate += DeltaTime;
	// Weather changes over game hours (10 real minutes); twice a second is smooth and costs nothing.
	if (SecondsSinceUpdate >= 0.5f)
	{
		SecondsSinceUpdate = 0.f;
		Refresh();
	}
}

FBharatWeatherState UBharatWeatherSubsystem::FromSample(const bharat::rules::FWeatherSample& Sample)
{
	FBharatWeatherState Out;
	Out.RainIntensity = static_cast<float>(Sample.RainIntensity);
	Out.TemperatureC = static_cast<float>(Sample.TemperatureC);
	Out.Humidity = static_cast<float>(Sample.Humidity);
	Out.Haze = static_cast<float>(Sample.Haze);
	Out.bThunder = Sample.bThunder;
	Out.Wetness = static_cast<float>(Sample.Wetness);
	Out.PuddleDepthM = static_cast<float>(Sample.PuddleDepthM);
	Out.FloodLevelM = static_cast<float>(Sample.FloodLevelM);
	Out.Season = static_cast<EBharatSeason>(Sample.Season);
	return Out;
}

FBharatWeatherState UBharatWeatherSubsystem::SampleAt(int64 ServerUnixSeconds) const
{
	return FromSample(bharat::rules::WeatherAt(ServerUnixSeconds, Climate, WorldSeed, Config));
}

void UBharatWeatherSubsystem::Refresh()
{
	const UBharatTimeSubsystem* Time = GetWorld() ? GetWorld()->GetSubsystem<UBharatTimeSubsystem>() : nullptr;
	const int64 Now = Time ? Time->GetServerUnixSeconds() : FDateTime::UtcNow().ToUnixTimestamp();
	State = SampleAt(Now);
	if (DebugRain >= 0.f)
	{
		State.RainIntensity = FMath::Clamp(DebugRain, 0.f, 1.f);
		State.Wetness = FMath::Max(State.Wetness, FMath::Min(1.f, 2.f * State.RainIntensity));
		State.PuddleDepthM = FMath::Max(State.PuddleDepthM, 0.03f * State.RainIntensity);
		State.FloodLevelM = FMath::Max(State.FloodLevelM, 0.45f * State.RainIntensity);
	}
	PushToMaterials();

	// Fire the event only when the weather visibly changes band (dry / drizzle / rain / heavy), not every refresh.
	const int32 Band = State.RainIntensity < 0.05f ? 0 : (State.RainIntensity < 0.3f ? 1 : (State.RainIntensity < 0.65f ? 2 : 3));
	if (Band != LastRainBand)
	{
		LastRainBand = Band;
		OnWeatherChanged.Broadcast(State);
	}
}

void UBharatWeatherSubsystem::PushToMaterials()
{
	UWorld* World = GetWorld();
	if (!WeatherCollection || !World)
	{
		return;
	}
	if (UMaterialParameterCollectionInstance* Instance = World->GetParameterCollectionInstance(WeatherCollection))
	{
		Instance->SetScalarParameterValue(TEXT("Rain"), State.RainIntensity);
		Instance->SetScalarParameterValue(TEXT("Wetness"), State.Wetness);
		Instance->SetScalarParameterValue(TEXT("Puddles"), FMath::Clamp(State.PuddleDepthM / 0.03f, 0.f, 1.f));
		Instance->SetScalarParameterValue(TEXT("FloodLevelM"), State.FloodLevelM);
		Instance->SetScalarParameterValue(TEXT("Haze"), State.Haze);
		Instance->SetScalarParameterValue(TEXT("TemperatureC"), State.TemperatureC);
	}
}

float UBharatWeatherSubsystem::GetWaterDepthAt(const FVector& Location) const
{
	const UWorld* World = GetWorld();
	const UBharatZoneSubsystem* Zones = World ? World->GetSubsystem<UBharatZoneSubsystem>() : nullptr;
	float Depth = State.PuddleDepthM;
	if (!Zones || State.FloodLevelM <= 0.f)
	{
		return Depth;
	}
	const FBharatTrafficZoneRow* Row = Zones->GetTrafficRow(Zones->GetZoneAt(Location));
	bool bLowStreet = Row && Row->bLowLying;
	if (!bLowStreet)
	{
		// Individual low-lying lanes (a dip under a rail bridge) flood even in zones that otherwise drain well.
		if (UBharatRoadGraphSubsystem* Roads = World->GetSubsystem<UBharatRoadGraphSubsystem>())
		{
			const FBharatLaneHit Hit = Roads->FindNearestLane(Location, 600.f);
			bLowStreet = Hit.IsValid() && Hit.Lane->bLowLying;
		}
	}
	if (bLowStreet)
	{
		const double Datum = Row ? Row->FloodDatumM : Location.Z / 100.0;
		Depth = FMath::Max(Depth, static_cast<float>(bharat::rules::FloodDepthM(Location.Z / 100.0, Datum, State.FloodLevelM)));
	}
	return Depth;
}

bool UBharatWeatherSubsystem::ShouldStallVehicle(const FVector& Location, float WadingDepthM) const
{
	return bharat::rules::ShouldStallInWater(GetWaterDepthAt(Location), WadingDepthM);
}

FText UBharatWeatherSubsystem::GetWeatherText() const
{
	if (State.bThunder)
	{
		return LOCTEXT("Thunder", "Thunderstorm");
	}
	if (State.RainIntensity >= 0.65f)
	{
		return LOCTEXT("HeavyRain", "Heavy rain");
	}
	if (State.RainIntensity >= 0.05f)
	{
		return LOCTEXT("Rain", "Rain");
	}
	if (State.Haze >= 0.4f)
	{
		return LOCTEXT("Haze", "Haze");
	}
	return LOCTEXT("Clear", "Clear");
}

#if BHARAT_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GBharatWeatherRainCommand(
	TEXT("Bharat.Weather.Rain"),
	TEXT("Bharat.Weather.Rain <0..1 | -1>: forces local rain intensity (-1 returns to the season's weather)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (UBharatWeatherSubsystem* Weather = World ? World->GetSubsystem<UBharatWeatherSubsystem>() : nullptr)
		{
			Weather->SetDebugRainOverride(Args.Num() > 0 ? FCString::Atof(*Args[0]) : -1.f);
		}
	}));

static FAutoConsoleCommandWithWorld GBharatWeatherShowCommand(
	TEXT("Bharat.Weather.Show"),
	TEXT("Bharat.Weather.Show: prints the current weather."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		if (const UBharatWeatherSubsystem* Weather = World ? World->GetSubsystem<UBharatWeatherSubsystem>() : nullptr)
		{
			const FBharatWeatherState& S = Weather->GetState();
			UE_LOG(LogBharatWeather, Display, TEXT("%s: rain %.2f, %.1f C, humidity %.2f, haze %.2f, wet %.2f, puddles %.3f m, flood %.2f m, season %s"),
				*Weather->GetWeatherText().ToString(), S.RainIntensity, S.TemperatureC, S.Humidity, S.Haze, S.Wetness, S.PuddleDepthM, S.FloodLevelM,
				*StaticEnum<EBharatSeason>()->GetNameStringByValue(static_cast<int64>(S.Season)));
		}
	}));
#endif

#undef LOCTEXT_NAMESPACE
