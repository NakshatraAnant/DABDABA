// Copyright DABDABA. All rights reserved.

#include "World/DabdabaTimeOfDay.h"

#include "Components/ExponentialHeightFogComponent.h"
#include "Components/LightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Core/DabdabaTimeSubsystem.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "World/DabdabaWeatherSubsystem.h"
#include "World/DabdabaWorldTypes.h"

UDabdabaTimeOfDayComponent::UDabdabaTimeOfDayComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// Lights only need a refresh every few frames; the sun moves 6x real speed, about 1.5 degrees per real minute.
	PrimaryComponentTick.TickInterval = 0.25f;
}

void UDabdabaTimeOfDayComponent::BeginPlay()
{
	Super::BeginPlay();
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		SetComponentTickEnabled(false);
		return;
	}
	if (!Sun)
	{
		// The level's first movable directional light is the sun when none is assigned.
		for (TActorIterator<ADirectionalLight> It(World); It; ++It)
		{
			if (*It != Moon)
			{
				Sun = *It;
				break;
			}
		}
	}
	if (!Sun)
	{
		UE_LOG(LogDabdabaTimeOfDay, Warning, TEXT("No directional light for the sun in %s; time of day has nothing to drive."), *World->GetMapName());
	}
	if (const UDabdabaTimeSubsystem* Time = World->GetSubsystem<UDabdabaTimeSubsystem>())
	{
		ApplyForServerTime(Time->GetServerUnixSeconds());
	}
}

void UDabdabaTimeOfDayComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (const UDabdabaTimeSubsystem* Time = GetWorld() ? GetWorld()->GetSubsystem<UDabdabaTimeSubsystem>() : nullptr)
	{
		ApplyForServerTime(Time->GetServerUnixSeconds());
	}
	SecondsSinceCapture += DeltaTime;
	if (SkyLight && SkyRecaptureSeconds > 0.f && SecondsSinceCapture >= SkyRecaptureSeconds)
	{
		SecondsSinceCapture = 0.f;
		if (USkyLightComponent* SkyComponent = SkyLight->GetLightComponent())
		{
			if (SkyComponent->Mobility == EComponentMobility::Movable)
			{
				SkyComponent->RecaptureSky();
			}
		}
	}
}

FRotator UDabdabaTimeOfDayComponent::SunRotation(const dabdaba::rules::FSolarPosition& SunPosition, float NorthYawDegrees)
{
	// Direction towards the sun is (yaw = north + azimuth, pitch = elevation); the light travels the opposite way.
	const double TowardsSunYaw = static_cast<double>(NorthYawDegrees) + SunPosition.AzimuthDeg;
	return FRotator(-SunPosition.ElevationDeg, FRotator::NormalizeAxis(TowardsSunYaw + 180.0), 0.0);
}

float UDabdabaTimeOfDayComponent::SunTemperatureK(double ElevationDeg)
{
	const double Alpha = FMath::Clamp(ElevationDeg / 30.0, 0.0, 1.0);
	return static_cast<float>(FMath::Lerp(2200.0, 6000.0, FMath::Sqrt(Alpha)));
}

float UDabdabaTimeOfDayComponent::DaylightFactor(double ElevationDeg)
{
	return static_cast<float>(FMath::Clamp((ElevationDeg + 6.0) / 21.0, 0.0, 1.0));
}

void UDabdabaTimeOfDayComponent::ApplyForServerTime(int64 ServerUnixSeconds)
{
	LastSun = dabdaba::rules::SolarPositionForGameTime(ServerUnixSeconds, LatitudeDeg, LongitudeDeg);
	const UDabdabaWeatherSubsystem* Weather = GetWorld() ? GetWorld()->GetSubsystem<UDabdabaWeatherSubsystem>() : nullptr;
	const float Rain = Weather ? Weather->GetRainIntensity() : 0.f;
	const float Haze = Weather ? Weather->GetHaze() : 0.f;

	const float Daylight = DaylightFactor(LastSun.ElevationDeg);
	if (Sun)
	{
		Sun->SetActorRotation(SunRotation(LastSun, NorthYawDegrees));
		if (ULightComponent* Light = Sun->GetLightComponent())
		{
			// Monsoon cloud cuts direct sunlight sharply; haze softens it a little.
			const float Cloud = 1.f - 0.75f * Rain - 0.25f * Haze;
			Light->SetIntensity(NoonSunLux * Daylight * FMath::Max(Cloud, 0.1f));
			Light->SetUseTemperature(true);
			Light->SetTemperature(SunTemperatureK(LastSun.ElevationDeg));
			Light->SetVisibility(LastSun.ElevationDeg > -6.0);
		}
	}
	if (Moon)
	{
		// A simple moon opposite the sun; the phase is not modelled in v1.
		dabdaba::rules::FSolarPosition MoonPosition;
		MoonPosition.ElevationDeg = -LastSun.ElevationDeg;
		MoonPosition.AzimuthDeg = FMath::Fmod(LastSun.AzimuthDeg + 180.0, 360.0);
		Moon->SetActorRotation(SunRotation(MoonPosition, NorthYawDegrees));
		if (ULightComponent* Light = Moon->GetLightComponent())
		{
			Light->SetIntensity(MoonLux * (1.f - Daylight) * (1.f - 0.6f * Rain));
			Light->SetVisibility(Daylight < 1.f);
		}
	}
	if (Fog)
	{
		if (UExponentialHeightFogComponent* FogComponent = Fog->GetComponent())
		{
			const float HazeAmount = FMath::Clamp(Haze + 0.5f * Rain, 0.f, 1.f);
			FogComponent->SetFogDensity(FMath::Lerp(static_cast<float>(FogDensityRange.X), static_cast<float>(FogDensityRange.Y), HazeAmount));
		}
	}
}

ADabdabaTimeOfDayActor::ADabdabaTimeOfDayActor()
{
	PrimaryActorTick.bCanEverTick = false;
	TimeOfDay = CreateDefaultSubobject<UDabdabaTimeOfDayComponent>(TEXT("TimeOfDay"));
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	bReplicates = false;
}

#if DABDABA_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorld GDabdabaTimeOfDaySunCommand(
	TEXT("Dabdaba.TimeOfDay.Sun"),
	TEXT("Dabdaba.TimeOfDay.Sun: prints the sun's elevation and azimuth for the current game time at Mumbai."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		const UDabdabaTimeSubsystem* Time = World ? World->GetSubsystem<UDabdabaTimeSubsystem>() : nullptr;
		if (!Time)
		{
			return;
		}
		const dabdaba::rules::FSolarPosition SunPosition = dabdaba::rules::SolarPositionForGameTime(Time->GetServerUnixSeconds(), dabdaba::rules::MumbaiLatitudeDeg, dabdaba::rules::MumbaiLongitudeDeg);
		const FDabdabaGameTime Now = Time->GetGameTime();
		UE_LOG(LogDabdabaTimeOfDay, Display, TEXT("Game %04d-%02d-%02d %02d:%02d: sun elevation %.1f deg, azimuth %.1f deg"),
			Now.Year, Now.Month, Now.Day, Now.Hour, Now.Minute, SunPosition.ElevationDeg, SunPosition.AzimuthDeg);
	}));
#endif
