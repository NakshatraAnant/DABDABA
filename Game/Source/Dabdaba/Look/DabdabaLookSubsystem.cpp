// Copyright DABDABA. All rights reserved.

#include "Look/DabdabaLookSubsystem.h"

#include "Camera/CameraComponent.h"
#include "Components/MeshComponent.h"
#include "Core/DabdabaContentSubsystem.h"
#include "Core/DabdabaTimeSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/Level.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/Texture.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Look/DabdabaLookEffects.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Misc/PackageName.h"
#include "Platform/DabdabaGraphicsTierSubsystem.h"
#include "World/DabdabaWeatherSubsystem.h"
#include "World/DabdabaWorldTypes.h"

#include <algorithm>

namespace DabdabaLookPrivate
{
	constexpr float TargetSeconds = 0.5f;
	/** A different stream from rain and traffic. */
	constexpr uint64 WindStream = 0x57494E4453545200ull;

	TAutoConsoleVariable<int32> GlobalLight(TEXT("dabdaba.Look.GlobalLight"), 0,
		TEXT("0: moving sun, sky light captured again now and then. 1: light baked at four times of day and blended. See DECISIONS.md D-831."));

	const UDabdabaContentSubsystem* ContentOf(const UWorld* World)
	{
		const UGameInstance* Game = World ? World->GetGameInstance() : nullptr;
		return Game ? Game->GetSubsystem<UDabdabaContentSubsystem>() : nullptr;
	}

	UDabdabaGraphicsTierSubsystem* TierOf(const UWorld* World)
	{
		const UGameInstance* Game = World ? World->GetGameInstance() : nullptr;
		return Game ? Game->GetSubsystem<UDabdabaGraphicsTierSubsystem>() : nullptr;
	}

	template <typename T>
	T* LoadIfMade(const FString& Path)
	{
		return FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(Path)) ? LoadObject<T>(nullptr, *Path) : nullptr;
	}
}

UDabdabaLookSubsystem* UDabdabaLookSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UDabdabaLookSubsystem>() : nullptr;
}

TStatId UDabdabaLookSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDabdabaLookSubsystem, STATGROUP_Tickables);
}

bool UDabdabaLookSubsystem::UsesBakedLight()
{
	return DabdabaLookPrivate::GlobalLight.GetValueOnGameThread() == 1;
}

void UDabdabaLookSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (const UDabdabaContentSubsystem* Content = DabdabaLookPrivate::ContentOf(&InWorld))
	{
		Presets = Content->GetAllRows<FDabdabaLookPresetRow>(DabdabaLookTables::Presets);
		Camera = Content->FindRow<FDabdabaLookCameraRow>(DabdabaLookTables::Camera, TEXT("default"));
	}
	if (InWorld.GetNetMode() != NM_DedicatedServer)
	{
		Collection = DabdabaLookPrivate::LoadIfMade<UMaterialParameterCollection>(CollectionPath);
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Volume = InWorld.SpawnActor<APostProcessVolume>(Params);
		if (Volume)
		{
			Volume->bUnbound = true;
		}
		Effects = InWorld.SpawnActor<ADabdabaLookEffects>(Params);
		if (UDabdabaGraphicsTierSubsystem* Tier = DabdabaLookPrivate::TierOf(&InWorld))
		{
			Tier->OnTierChanged.AddUniqueDynamic(this, &UDabdabaLookSubsystem::HandleTierChanged);
		}
		LevelAddedHandle = FWorldDelegates::LevelAddedToWorld.AddUObject(this, &UDabdabaLookSubsystem::HandleLevelAdded);
		DressWorld();
	}
	Settle();
}

void UDabdabaLookSubsystem::Deinitialize()
{
	FWorldDelegates::LevelAddedToWorld.Remove(LevelAddedHandle);
	if (UDabdabaGraphicsTierSubsystem* Tier = DabdabaLookPrivate::TierOf(GetWorld()))
	{
		Tier->OnTierChanged.RemoveDynamic(this, &UDabdabaLookSubsystem::HandleTierChanged);
	}
	Presets.Reset();
	Camera = nullptr;
	Era = nullptr;
	Super::Deinitialize();
}

// ------------------------------------------------------------------------------------------------------- scenes

void UDabdabaLookSubsystem::SetScene(const FDabdabaLookScene& InScene)
{
	Scene = InScene;
	Era = InScene.Era.IsNone() ? nullptr : UDabdabaEraLook::Find(this, InScene.Era);
	if (UDabdabaWeatherSubsystem* Weather = GetWorld()->GetSubsystem<UDabdabaWeatherSubsystem>())
	{
		Weather->SetSceneWeather(InScene.Rain, InScene.Haze, InScene.Wet, InScene.Month);
	}
	DressWorld();
	Settle();
}

void UDabdabaLookSubsystem::ClearScene()
{
	Scene.Reset();
	Era = nullptr;
	if (UDabdabaWeatherSubsystem* Weather = GetWorld()->GetSubsystem<UDabdabaWeatherSubsystem>())
	{
		Weather->ClearSceneWeather();
	}
	Settle();
}

void UDabdabaLookSubsystem::SetHistoryScene(FName HistoryMission, bool bToday)
{
	const UDabdabaContentSubsystem* Content = DabdabaLookPrivate::ContentOf(GetWorld());
	if (!Content)
	{
		return;
	}
	for (const FDabdabaLookEraRow* Row : Content->GetAllRows<FDabdabaLookEraRow>(DabdabaLookTables::Eras))
	{
		if (Row->HistoryMission != HistoryMission.ToString())
		{
			continue;
		}
		// The site today keeps the chapter's date and hour under today's light, so only the century changes.
		FDabdabaLookScene Wanted;
		Wanted.LatitudeDeg = Row->Latitude;
		Wanted.LongitudeDeg = Row->Longitude;
		Wanted.Month = Row->Month;
		Wanted.Day = Row->Day;
		Wanted.Hour = Row->Hour;
		Wanted.Rain = bToday ? 0.f : Row->Rain;
		Wanted.Haze = Row->Haze;
		Wanted.Wet = FMath::Min(1.f, 2.f * Wanted.Rain);
		Wanted.Era = bToday ? FName() : FName(*Row->Id);
		SetScene(Wanted);
		return;
	}
	UE_LOG(LogDabdabaLook, Warning, TEXT("History mission %s has no era look"), *HistoryMission.ToString());
}

dabdaba::rules::FSolarPosition UDabdabaLookSubsystem::GetSun(int64 ServerUnixSeconds, double LatitudeDeg, double LongitudeDeg) const
{
	if (!Scene.IsSet())
	{
		return dabdaba::rules::SolarPositionForGameTime(ServerUnixSeconds, LatitudeDeg, LongitudeDeg);
	}
	// The sun's path on a date barely changes over the centuries, so any recent year will do.
	return dabdaba::rules::SolarPosition(Scene->LatitudeDeg, Scene->LongitudeDeg, 2026, Scene->Month, Scene->Day, Scene->Hour, dabdaba::rules::IstUtcOffsetHours);
}

// ----------------------------------------------------------------------------------------------------- switches

float UDabdabaLookSubsystem::FeatureFor(const FDabdabaLookFeatureRow& Row, int32 TierIndex)
{
	return TierIndex <= 0 ? Row.Standard : (TierIndex == 1 ? Row.High : Row.Ultra);
}

float UDabdabaLookSubsystem::Feature(FName Id) const
{
	const UDabdabaContentSubsystem* Content = DabdabaLookPrivate::ContentOf(GetWorld());
	const UDabdabaGraphicsTierSubsystem* Tier = DabdabaLookPrivate::TierOf(GetWorld());
	const FDabdabaLookFeatureRow* Row = Content ? Content->FindRow<FDabdabaLookFeatureRow>(DabdabaLookTables::Features, Id) : nullptr;
	return Row ? FeatureFor(*Row, Tier ? static_cast<int32>(Tier->GetTier()) : 0) : 0.f;
}

void UDabdabaLookSubsystem::SetUpCamera(UCameraComponent* InCamera, bool bInVehicle)
{
	const UDabdabaContentSubsystem* Content = InCamera ? DabdabaLookPrivate::ContentOf(InCamera->GetWorld()) : nullptr;
	if (const FDabdabaLookCameraRow* Row = Content ? Content->FindRow<FDabdabaLookCameraRow>(DabdabaLookTables::Camera, TEXT("default")) : nullptr)
	{
		InCamera->SetFieldOfView(bInVehicle ? Row->InVehicleFieldOfView : Row->FieldOfView);
	}
}

int32 UDabdabaLookSubsystem::ClutterLevel(const AActor& Actor)
{
	for (const FName& Tag : Actor.Tags)
	{
		FString Level = Tag.ToString();
		if (Level.RemoveFromStart(TEXT("Clutter.")))
		{
			return FMath::Clamp(FCString::Atoi(*Level), 1, 3);
		}
	}
	return 0;
}

void UDabdabaLookSubsystem::DressLevel(ULevel* Level) const
{
	if (!Level || GetWorld()->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const int32 Shown = FMath::RoundToInt32(Feature(TEXT("clutter_detail")));
	for (AActor* Actor : Level->Actors)
	{
		if (!IsValid(Actor))
		{
			continue;
		}
		if (const int32 Wanted = ClutterLevel(*Actor))
		{
			Actor->SetActorHiddenInGame(Wanted > Shown);
		}
		for (int32 Index = 0; Era && Index < Actor->Tags.Num(); ++Index)
		{
			FString Slot = Actor->Tags[Index].ToString();
			const FString Surface = Slot.RemoveFromStart(TEXT("Surface.")) ? Era->Look.FindSurface(Slot) : FString();
			UMaterialInterface* Material = Surface.IsEmpty() ? nullptr
				: DabdabaLookPrivate::LoadIfMade<UMaterialInterface>(FString::Printf(TEXT("/Game/World/Look/Surfaces/MI_%s.MI_%s"), *Surface, *Surface));
			if (Material)
			{
				Actor->ForEachComponent<UMeshComponent>(false, [Material](UMeshComponent* Mesh) { Mesh->SetMaterial(0, Material); });
			}
		}
	}
}

void UDabdabaLookSubsystem::DressWorld() const
{
	for (ULevel* Level : GetWorld()->GetLevels())
	{
		DressLevel(Level);
	}
}

void UDabdabaLookSubsystem::HandleLevelAdded(ULevel* Level, UWorld* InWorld)
{
	if (InWorld == GetWorld())
	{
		DressLevel(Level);
	}
}

void UDabdabaLookSubsystem::HandleTierChanged(EDabdabaGraphicsTier)
{
	DressWorld();
	Settle();
}

// -------------------------------------------------------------------------------------------------------- light

FDabdabaLookGrade UDabdabaLookSubsystem::Blend(const TArray<const FDabdabaLookPresetRow*>& InPresets, const dabdaba::rules::FLookWeights& Weights)
{
	if (InPresets.Num() != static_cast<int32>(Weights.size()))
	{
		return FDabdabaLookGrade();
	}
	FDabdabaLookGrade Out = FDabdabaLookGrade::Zero();
	for (int32 Index = 0; Index < InPresets.Num(); ++Index)
	{
		Out.AddWeighted(InPresets[Index]->ToGrade(), static_cast<float>(Weights[Index]));
	}
	return Out;
}

void UDabdabaLookSubsystem::UpdateTarget()
{
	const UWorld* World = GetWorld();
	const UDabdabaTimeSubsystem* Time = World->GetSubsystem<UDabdabaTimeSubsystem>();
	const UDabdabaWeatherSubsystem* Weather = World->GetSubsystem<UDabdabaWeatherSubsystem>();
	const int64 Now = Time ? Time->GetServerUnixSeconds() : FDateTime::UtcNow().ToUnixTimestamp();
	Sun = GetSun(Now, dabdaba::rules::MumbaiLatitudeDeg, dabdaba::rules::MumbaiLongitudeDeg);
	bMorning = Sun.AzimuthDeg < 180.0;

	dabdaba::rules::FLookMoment Moment;
	Moment.SunElevationDeg = Sun.ElevationDeg;
	Moment.bMorning = bMorning;
	Moment.Month = Scene.IsSet() ? Scene->Month : (Time ? Time->GetGameTime().Month : 1);
	Moment.Rain = Weather ? Weather->GetRainIntensity() : 0.0;
	Moment.Haze = Weather ? Weather->GetHaze() : 0.0;
	Wind = dabdaba::rules::WindAt(Now, Moment.Rain, static_cast<uint64>(FDabdabaWorldStatics::GetSettings(this).WorldSeed) ^ DabdabaLookPrivate::WindStream);

	if (Era)
	{
		Target = Era->Look.ToGrade();
		TargetLut = Era->Look.Lut;
		LutStrength = 1.f;
		return;
	}
	const dabdaba::rules::FLookWeights Weights = dabdaba::rules::LookWeights(Moment);
	Target = Blend(Presets, Weights);
	// More or less haze than usual thickens or clears the air within any preset.
	Target.FogDensity *= 0.6f + static_cast<float>(Moment.Haze);
	const int32 Strongest = static_cast<int32>(std::max_element(Weights.begin(), Weights.end()) - Weights.begin());
	if (Presets.IsValidIndex(Strongest))
	{
		// A grade fades out before the next one fades in, so two tables never swap in plain sight.
		TargetLut = Presets[Strongest]->Lut;
		LutStrength = FMath::Clamp(static_cast<float>(Weights[Strongest]) * 2.f - 1.f, 0.f, 1.f);
	}
}

void UDabdabaLookSubsystem::Tick(float DeltaTime)
{
	SecondsSinceTarget += DeltaTime;
	if (SecondsSinceTarget < DabdabaLookPrivate::TargetSeconds || Presets.Num() == 0)
	{
		return;
	}
	const float Step = SecondsSinceTarget;
	SecondsSinceTarget = 0.f;
	UpdateTarget();
	const float Alpha = 1.f - FMath::Exp(-3.f * Step / FMath::Max(Camera ? Camera->PresetBlendSeconds : 8.f, 0.1f));
	FDabdabaLookGrade Next = FDabdabaLookGrade::Zero();
	Next.AddWeighted(Grade, 1.f - Alpha);
	Next.AddWeighted(Target, Alpha);
	Grade = Next;
	Apply();
}

void UDabdabaLookSubsystem::Settle()
{
	if (Presets.Num() > 0)
	{
		UpdateTarget();
		Grade = Target;
		Apply();
	}
}

void UDabdabaLookSubsystem::Apply()
{
	if (Volume)
	{
		FPostProcessSettings& S = Volume->Settings;
		S.bOverride_AutoExposureMethod = true;
		S.AutoExposureMethod = AEM_Manual;
		S.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
		S.AutoExposureApplyPhysicalCameraExposure = false;
		S.bOverride_AutoExposureBias = true;
		S.AutoExposureBias = Grade.ExposureBias;
		S.bOverride_BloomIntensity = true;
		S.BloomIntensity = Feature(TEXT("bloom")) > 0.f ? Grade.Bloom : 0.f;
		S.bOverride_BloomThreshold = true;
		S.BloomThreshold = Camera ? Camera->BloomThreshold : 1.2f;
		S.bOverride_VignetteIntensity = true;
		S.VignetteIntensity = Camera ? Camera->Vignette : 0.12f;
		S.bOverride_SceneFringeIntensity = true;
		S.SceneFringeIntensity = Camera ? Camera->ChromaticAberration : 0.f;
		S.bOverride_MotionBlurAmount = true;
		S.MotionBlurAmount = Camera ? Camera->MotionBlur : 0.f;
		S.bOverride_FilmGrainIntensity = true;
		S.FilmGrainIntensity = Camera ? Camera->FilmGrain : 0.f;
		S.bOverride_ColorSaturation = true;
		S.ColorSaturation = FVector4(1.0, 1.0, 1.0, Grade.Saturation);
		S.bOverride_ColorContrast = true;
		S.ColorContrast = FVector4(1.0, 1.0, 1.0, Grade.Contrast);

		if (!Luts.Contains(TargetLut))
		{
			// Looked up once. A table that is not made yet stays null and the grade runs without it.
			Luts.Add(TargetLut, DabdabaLookPrivate::LoadIfMade<UTexture>(TargetLut));
		}
		UTexture* Lut = Luts.FindRef(TargetLut);
		S.bOverride_ColorGradingLUT = true;
		S.ColorGradingLUT = Lut;
		S.bOverride_ColorGradingIntensity = true;
		S.ColorGradingIntensity = Lut && Feature(TEXT("lut")) > 0.f ? LutStrength : 0.f;
	}
	PushToMaterials();
	if (Effects)
	{
		Effects->Refresh(*this);
	}
}

void UDabdabaLookSubsystem::PushToMaterials() const
{
	UMaterialParameterCollectionInstance* Instance = Collection ? GetWorld()->GetParameterCollectionInstance(Collection) : nullptr;
	if (!Instance)
	{
		return;
	}
	const std::array<double, 4> Baked = dabdaba::rules::BakedLightWeights(Sun.ElevationDeg, bMorning);
	Instance->SetVectorParameterValue(TEXT("BakedLight"), UsesBakedLight() ? FLinearColor(static_cast<float>(Baked[0]), static_cast<float>(Baked[1]),
		static_cast<float>(Baked[2]), static_cast<float>(Baked[3])) : FLinearColor(0.f, 0.f, 0.f, 0.f));
	// World +X is east and +Y is south (Tools/MapPipeline). Alpha is the speed in metres a second.
	const double Towards = FMath::DegreesToRadians(Wind.TowardsDeg);
	Instance->SetVectorParameterValue(TEXT("Wind"), FLinearColor(static_cast<float>(FMath::Sin(Towards)), static_cast<float>(-FMath::Cos(Towards)), 0.f,
		Feature(TEXT("wind_motion")) > 0.f ? static_cast<float>(Wind.Speed) : 0.f));
	Instance->SetScalarParameterValue(TEXT("Night"), Sun.ElevationDeg < 0.0 ? 1.f : 0.f);
	Instance->SetScalarParameterValue(TEXT("PuddleRipples"), Feature(TEXT("puddle_ripples")));
	Instance->SetScalarParameterValue(TEXT("RainStreaks"), Feature(TEXT("rain_streaks")));
	Instance->SetScalarParameterValue(TEXT("WetPeople"), Feature(TEXT("wet_people")));
	Instance->SetScalarParameterValue(TEXT("SkinShading"), Feature(TEXT("skin_shading")));
	Instance->SetScalarParameterValue(TEXT("Clearcoat"), Feature(TEXT("paint_clearcoat")));
	Instance->SetScalarParameterValue(TEXT("VehicleDents"), Feature(TEXT("vehicle_dents")));
	Instance->SetScalarParameterValue(TEXT("WrinkleNormals"), Feature(TEXT("wrinkle_normals")));
}

#if DABDABA_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GDabdabaLookCommand(
	TEXT("Dabdaba.Look"),
	TEXT("Dabdaba.Look: shows the light now. Dabdaba.Look <hour> [month] [rain] [haze]: fixes it. Dabdaba.Look era <history mission>. Dabdaba.Look off."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UDabdabaLookSubsystem* Look = UDabdabaLookSubsystem::Get(World);
		if (!Look)
		{
			return;
		}
		if (Args.Num() > 0 && Args[0] == TEXT("off"))
		{
			Look->ClearScene();
		}
		else if (Args.Num() > 1 && Args[0] == TEXT("era"))
		{
			Look->SetHistoryScene(FName(*Args[1]), false);
		}
		else if (Args.Num() > 0)
		{
			FDabdabaLookScene Scene;
			Scene.LatitudeDeg = dabdaba::rules::MumbaiLatitudeDeg;
			Scene.LongitudeDeg = dabdaba::rules::MumbaiLongitudeDeg;
			Scene.Hour = FMath::Clamp(FCString::Atof(*Args[0]), 0.f, 24.f);
			Scene.Month = Args.Num() > 1 ? FMath::Clamp(FCString::Atoi(*Args[1]), 1, 12) : 1;
			Scene.Rain = Args.Num() > 2 ? FMath::Clamp(FCString::Atof(*Args[2]), 0.f, 1.f) : 0.f;
			Scene.Haze = Args.Num() > 3 ? FMath::Clamp(FCString::Atof(*Args[3]), 0.f, 1.f) : 0.3f;
			Scene.Wet = FMath::Min(1.f, 2.f * Scene.Rain);
			Look->SetScene(Scene);
		}
		const FDabdabaLookGrade& Grade = Look->GetGrade();
		UE_LOG(LogDabdabaLook, Display, TEXT("sun x%.2f at %.1f deg, sky x%.2f, fog %.3f, exposure %+.2f, saturation %.2f, wind %.1f m/s towards %.0f"),
			Grade.SunScale, Look->GetSunElevationDeg(), Grade.SkyScale, Grade.FogDensity, Grade.ExposureBias, Grade.Saturation, Look->GetWind().Speed, Look->GetWind().TowardsDeg);
	}));
#endif
