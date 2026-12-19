// Copyright DABDABA. All rights reserved.

#include "World/DabdabaWeatherSubsystem.h"

#include "Core/DabdabaContentSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/DateTime.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "World/DabdabaRoadGraphSubsystem.h"
#include "World/DabdabaWorldTypes.h"
#include "World/DabdabaZoneSubsystem.h"

#define LOCTEXT_NAMESPACE "DabdabaWeather"

void UDabdabaWeatherSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Climate = FDabdabaWorldStatics::ClimateFromTable(nullptr);
}

void UDabdabaWeatherSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	const UGameInstance* GameInstance = InWorld.GetGameInstance();
	const UDabdabaContentSubsystem* Content = GameInstance ? GameInstance->GetSubsystem<UDabdabaContentSubsystem>() : nullptr;
	Climate = FDabdabaWorldStatics::ClimateFromTable(Content ? Content->GetTable(DabdabaWorldTables::Climate) : nullptr);
	const FDabdabaTrafficSettingsRow& Settings = FDabdabaWorldStatics::GetSettings(this);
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
			UE_LOG(LogDabdabaWeather, Log, TEXT("No %s yet; weather drives gameplay but not materials (docs/manual/WS-E.md)."), WeatherCollectionPath);
		}
	}
	Refresh();
}

TStatId UDabdabaWeatherSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDabdabaWeatherSubsystem, STATGROUP_Tickables);
}

void UDabdabaWeatherSubsystem::Tick(float DeltaTime)
{
	SecondsSinceUpdate += DeltaTime;
	// Weather changes over game hours (10 real minutes); twice a second is smooth and costs nothing.
	if (SecondsSinceUpdate >= 0.5f)
	{
		SecondsSinceUpdate = 0.f;
		Refresh();
	}
}

FDabdabaWeatherState UDabdabaWeatherSubsystem::FromSample(const dabdaba::rules::FWeatherSample& Sample)
{
	FDabdabaWeatherState Out;
	Out.RainIntensity = static_cast<float>(Sample.RainIntensity);
	Out.TemperatureC = static_cast<float>(Sample.TemperatureC);
	Out.Humidity = static_cast<float>(Sample.Humidity);
	Out.Haze = static_cast<float>(Sample.Haze);
	Out.bThunder = Sample.bThunder;
	Out.Wetness = static_cast<float>(Sample.Wetness);
	Out.PuddleDepthM = static_cast<float>(Sample.PuddleDepthM);
	Out.FloodLevelM = static_cast<float>(Sample.FloodLevelM);
	Out.Season = static_cast<EDabdabaSeason>(Sample.Season);
	return Out;
}

FDabdabaWeatherState UDabdabaWeatherSubsystem::SampleAt(int64 ServerUnixSeconds) const
{
	return FromSample(dabdaba::rules::WeatherAt(ServerUnixSeconds, Climate, WorldSeed, Config));
}

void UDabdabaWeatherSubsystem::SetSceneWeather(float Rain, float Haze, float Wet, int32 Month)
{
	const int32 SafeMonth = FMath::Clamp(Month, 1, 12);
	const dabdaba::rules::FMonthClimate& Usual = Climate[SafeMonth - 1];
	FDabdabaWeatherState Scene;
	Scene.RainIntensity = FMath::Clamp(Rain, 0.f, 1.f);
	Scene.Haze = FMath::Clamp(Haze, 0.f, 1.f);
	Scene.Wetness = FMath::Clamp(Wet, 0.f, 1.f);
	Scene.PuddleDepthM = 0.03f * Scene.Wetness;
	// Low streets fill only in a downpour.
	Scene.FloodLevelM = Scene.RainIntensity >= 0.65f ? 0.45f * Scene.RainIntensity : 0.f;
	Scene.TemperatureC = static_cast<float>(0.5 * (Usual.TempMinC + Usual.TempMaxC));
	Scene.Humidity = Scene.RainIntensity > 0.f ? 0.95f : static_cast<float>(Usual.Humidity);
	Scene.Season = static_cast<EDabdabaSeason>(dabdaba::rules::SeasonForMonth(SafeMonth));
	SceneState = Scene;
	Refresh();
}

void UDabdabaWeatherSubsystem::ClearSceneWeather()
{
	SceneState.Reset();
	Refresh();
}

void UDabdabaWeatherSubsystem::Refresh()
{
	const UDabdabaTimeSubsystem* Time = GetWorld() ? GetWorld()->GetSubsystem<UDabdabaTimeSubsystem>() : nullptr;
	const int64 Now = Time ? Time->GetServerUnixSeconds() : FDateTime::UtcNow().ToUnixTimestamp();
	State = SceneState.IsSet() ? SceneState.GetValue() : SampleAt(Now);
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

void UDabdabaWeatherSubsystem::PushToMaterials()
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

float UDabdabaWeatherSubsystem::GetWaterDepthAt(const FVector& Location) const
{
	const UWorld* World = GetWorld();
	const UDabdabaZoneSubsystem* Zones = World ? World->GetSubsystem<UDabdabaZoneSubsystem>() : nullptr;
	float Depth = State.PuddleDepthM;
	if (!Zones || State.FloodLevelM <= 0.f)
	{
		return Depth;
	}
	const FDabdabaTrafficZoneRow* Row = Zones->GetTrafficRow(Zones->GetZoneAt(Location));
	bool bLowStreet = Row && Row->bLowLying;
	if (!bLowStreet)
	{
		// Individual low-lying lanes (a dip under a rail bridge) flood even in zones that otherwise drain well.
		if (UDabdabaRoadGraphSubsystem* Roads = World->GetSubsystem<UDabdabaRoadGraphSubsystem>())
		{
			const FDabdabaLaneHit Hit = Roads->FindNearestLane(Location, 600.f);
			bLowStreet = Hit.IsValid() && Hit.Lane->bLowLying;
		}
	}
	if (bLowStreet)
	{
		const double Datum = Row ? Row->FloodDatumM : Location.Z / 100.0;
		Depth = FMath::Max(Depth, static_cast<float>(dabdaba::rules::FloodDepthM(Location.Z / 100.0, Datum, State.FloodLevelM)));
	}
	return Depth;
}

bool UDabdabaWeatherSubsystem::ShouldStallVehicle(const FVector& Location, float WadingDepthM) const
{
	return dabdaba::rules::ShouldStallInWater(GetWaterDepthAt(Location), WadingDepthM);
}

FText UDabdabaWeatherSubsystem::GetWeatherText() const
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

#if DABDABA_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GDabdabaWeatherRainCommand(
	TEXT("Dabdaba.Weather.Rain"),
	TEXT("Dabdaba.Weather.Rain <0..1 | -1>: forces local rain intensity (-1 returns to the season's weather)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (UDabdabaWeatherSubsystem* Weather = World ? World->GetSubsystem<UDabdabaWeatherSubsystem>() : nullptr)
		{
			Weather->SetDebugRainOverride(Args.Num() > 0 ? FCString::Atof(*Args[0]) : -1.f);
		}
	}));

static FAutoConsoleCommandWithWorld GDabdabaWeatherShowCommand(
	TEXT("Dabdaba.Weather.Show"),
	TEXT("Dabdaba.Weather.Show: prints the current weather."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		if (const UDabdabaWeatherSubsystem* Weather = World ? World->GetSubsystem<UDabdabaWeatherSubsystem>() : nullptr)
		{
			const FDabdabaWeatherState& S = Weather->GetState();
			UE_LOG(LogDabdabaWeather, Display, TEXT("%s: rain %.2f, %.1f C, humidity %.2f, haze %.2f, wet %.2f, puddles %.3f m, flood %.2f m, season %s"),
				*Weather->GetWeatherText().ToString(), S.RainIntensity, S.TemperatureC, S.Humidity, S.Haze, S.Wetness, S.PuddleDepthM, S.FloodLevelM,
				*StaticEnum<EDabdabaSeason>()->GetNameStringByValue(static_cast<int64>(S.Season)));
		}
	}));
#endif

#undef LOCTEXT_NAMESPACE
