// Copyright DABDABA. All rights reserved.

#include "Look/DabdabaLookEffects.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WindDirectionalSourceComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/WindDirectionalSource.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Look/DabdabaLookSubsystem.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "World/DabdabaWeatherSubsystem.h"
#include "World/DabdabaWorldTypes.h"
#include "World/DabdabaZoneSubsystem.h"

namespace DabdabaLookEffectsPrivate
{
	constexpr float LampRangeCm = 6000.f;
	/** Head of a lamp post above its foot (the pipeline's lamp mesh). */
	constexpr float LampHeightCm = 750.f;
	constexpr double LampSearchSeconds = 5.0;
	/** The plane of /Engine/BasicShapes is one metre wide. */
	constexpr float FloodWidthM = 400.f;

	template <typename T>
	T* LoadIfMade(const TCHAR* Path)
	{
		return FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(FString(Path))) ? LoadObject<T>(nullptr, Path) : nullptr;
	}
}

ADabdabaLookEffects::ADabdabaLookEffects()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	bReplicates = false;
	SetCanBeDamaged(false);
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Rain = CreateDefaultSubobject<UNiagaraComponent>(TEXT("Rain"));
	Rain->SetupAttachment(RootComponent);
	Rain->SetAutoActivate(false);
	Flood = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Flood"));
	Flood->SetupAttachment(RootComponent);
	Flood->SetUsingAbsoluteLocation(true);
	Flood->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Flood->SetCastShadow(false);
	Flood->SetVisibility(false);
}

void ADabdabaLookEffects::BeginPlay()
{
	Super::BeginPlay();
	Rain->SetAsset(DabdabaLookEffectsPrivate::LoadIfMade<UNiagaraSystem>(RainPath));
	if (UMaterialInterface* Water = DabdabaLookEffectsPrivate::LoadIfMade<UMaterialInterface>(FloodMaterialPath))
	{
		Flood->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")));
		Flood->SetMaterial(0, Water);
		Flood->SetWorldScale3D(FVector(DabdabaLookEffectsPrivate::FloodWidthM, DabdabaLookEffectsPrivate::FloodWidthM, 1.0));
	}
}

bool ADabdabaLookEffects::GetView(FVector& OutView) const
{
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	if (!Player || !Player->IsLocalController() || !Player->PlayerCameraManager)
	{
		return false;
	}
	OutView = Player->PlayerCameraManager->GetCameraLocation();
	return true;
}

void ADabdabaLookEffects::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	FVector View;
	if (Rain->IsActive() && GetView(View))
	{
		SetActorLocation(View);
	}
}

void ADabdabaLookEffects::Refresh(const UDabdabaLookSubsystem& Look)
{
	FVector View;
	if (!HasActorBegunPlay() || !GetView(View))
	{
		return;
	}
	RefreshRain(Look, View);
	RefreshFlood(Look, View);
	RefreshWind(Look);
	RefreshLamps(Look, View);
}

void ADabdabaLookEffects::RefreshRain(const UDabdabaLookSubsystem& Look, const FVector& View)
{
	const UDabdabaWeatherSubsystem* Weather = GetWorld()->GetSubsystem<UDabdabaWeatherSubsystem>();
	const float Amount = Weather ? Weather->GetRainIntensity() : 0.f;
	// No rain under a roof. The rain outside a window is the window material's job.
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DabdabaRainRoof), false);
	const bool bRoof = Amount > 0.f && GetWorld()->LineTraceTestByChannel(View, View + FVector(0.0, 0.0, 3000.0), ECC_Visibility, Params);
	const bool bFalls = Amount > 0.02f && !bRoof && Rain->GetAsset();
	if (bFalls)
	{
		const dabdaba::rules::FWind Wind = Look.GetWind();
		const double Towards = FMath::DegreesToRadians(Wind.TowardsDeg);
		Rain->SetVariableFloat(TEXT("Rain"), Amount);
		Rain->SetVariableFloat(TEXT("Scale"), Look.Feature(TEXT("rain_scale")));
		Rain->SetVariableFloat(TEXT("Splash"), Look.Feature(TEXT("rain_splash")));
		Rain->SetVariableVec3(TEXT("Wind"), FVector(FMath::Sin(Towards), -FMath::Cos(Towards), 0.0) * Wind.Speed * 100.0);
	}
	if (bFalls != Rain->IsActive())
	{
		Rain->SetActive(bFalls);
	}
}

void ADabdabaLookEffects::RefreshFlood(const UDabdabaLookSubsystem& Look, const FVector& View)
{
	const UDabdabaWeatherSubsystem* Weather = GetWorld()->GetSubsystem<UDabdabaWeatherSubsystem>();
	const UDabdabaZoneSubsystem* Zones = GetWorld()->GetSubsystem<UDabdabaZoneSubsystem>();
	const FDabdabaTrafficZoneRow* Zone = Zones ? Zones->GetTrafficRow(Zones->GetZoneAt(View)) : nullptr;
	const float Level = Weather ? Weather->GetState().FloodLevelM : 0.f;
	const bool bShow = Flood->GetStaticMesh() && Zone && Zone->bLowLying && Level > 0.02f && Look.Feature(TEXT("flood_surface")) > 0.f;
	Flood->SetVisibility(bShow);
	if (bShow)
	{
		// The same height the stalling rule uses (WeatherRules FloodDepthM). Whole metres, so the waves do not slide.
		Flood->SetWorldLocation(FVector(FMath::GridSnap(View.X, 100.0), FMath::GridSnap(View.Y, 100.0), (Zone->FloodDatumM + Level) * 100.0));
	}
}

void ADabdabaLookEffects::RefreshWind(const UDabdabaLookSubsystem& Look)
{
	const bool bCloth = Look.Feature(TEXT("wind_motion")) >= 2.f;
	if (bCloth && !WindSource)
	{
		FActorSpawnParameters Params;
		Params.Owner = this;
		Params.ObjectFlags |= RF_Transient;
		WindSource = GetWorld()->SpawnActor<AWindDirectionalSource>(Params);
	}
	if (!WindSource)
	{
		return;
	}
	const dabdaba::rules::FWind Wind = Look.GetWind();
	// Yaw 0 is +X, which is east: 90 degrees clockwise from north.
	WindSource->SetActorRotation(FRotator(0.0, Wind.TowardsDeg - 90.0, 0.0));
	if (UWindDirectionalSourceComponent* Source = WindSource->GetComponent())
	{
		Source->SetStrength(bCloth ? static_cast<float>(Wind.Speed) * 0.1f : 0.f);
		Source->SetSpeed(static_cast<float>(Wind.Speed) * 0.1f);
	}
}

FLinearColor ADabdabaLookEffects::LampColour(const FVector& Location)
{
	const uint32 Hash = HashCombine(GetTypeHash(FMath::RoundToInt64(Location.X / 100.0)), GetTypeHash(FMath::RoundToInt64(Location.Y / 100.0)));
	return Hash % 5 < 2 ? FLinearColor(1.f, 0.56f, 0.2f) : FLinearColor(0.86f, 0.92f, 1.f);
}

void ADabdabaLookEffects::RefreshLamps(const UDabdabaLookSubsystem& Look, const FVector& View)
{
	const bool bLit = Look.GetSunElevationDeg() < -1.0;
	const int32 Wanted = bLit ? FMath::RoundToInt32(Look.Feature(TEXT("street_lights"))) : 0;
	const double Now = GetWorld()->GetTimeSeconds();
	if (bLit && Now >= NextLampSearch)
	{
		NextLampSearch = Now + DabdabaLookEffectsPrivate::LampSearchSeconds;
		LampPosts.Reset();
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		{
			if (It->ActorHasTag(TEXT("Prop.lamp")))
			{
				It->ForEachComponent<UInstancedStaticMeshComponent>(false, [this](UInstancedStaticMeshComponent* Mesh) { LampPosts.Add(Mesh); });
			}
		}
	}

	TArray<FVector> Near;
	for (int32 Index = 0; bLit && Index < LampPosts.Num(); ++Index)
	{
		const UInstancedStaticMeshComponent* Posts = LampPosts[Index].Get();
		if (!Posts)
		{
			continue;
		}
		for (const int32 Instance : Posts->GetInstancesOverlappingSphere(View, DabdabaLookEffectsPrivate::LampRangeCm, true))
		{
			FTransform Post;
			if (Posts->GetInstanceTransform(Instance, Post, true))
			{
				Near.Add(Post.GetLocation() + FVector(0.0, 0.0, DabdabaLookEffectsPrivate::LampHeightCm));
			}
		}
	}
	Near.Sort([&View](const FVector& A, const FVector& B) { return FVector::DistSquared(A, View) < FVector::DistSquared(B, View); });

	while (Lamps.Num() < Wanted)
	{
		UPointLightComponent* Lamp = NewObject<UPointLightComponent>(this);
		Lamp->SetMobility(EComponentMobility::Movable);
		Lamp->SetUsingAbsoluteLocation(true);
		Lamp->SetupAttachment(RootComponent);
		Lamp->SetCastShadows(false);
		Lamp->SetIntensityUnits(ELightUnits::Candelas);
		Lamp->SetAttenuationRadius(1600.f);
		Lamp->RegisterComponent();
		Lamps.Add(Lamp);
	}
	for (int32 Index = 0; Index < Lamps.Num(); ++Index)
	{
		const bool bOn = Index < Wanted && Near.IsValidIndex(Index);
		Lamps[Index]->SetVisibility(bOn);
		if (bOn)
		{
			Lamps[Index]->SetWorldLocation(Near[Index]);
			Lamps[Index]->SetLightColor(LampColour(Near[Index]));
			// The farthest lamps fade, so none pops on when the player walks.
			const float Share = static_cast<float>(FVector::Dist(Near[Index], View)) / DabdabaLookEffectsPrivate::LampRangeCm;
			Lamps[Index]->SetIntensity(8.f * FMath::Clamp((1.f - Share) * 4.f, 0.f, 1.f));
		}
	}
}
