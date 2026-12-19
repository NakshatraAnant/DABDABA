// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Engine/DataTable.h"

#include "DabdabaLookTypes.generated.h"

/** Light, air and grade at one moment. The rows below carry the same fields; the subsystem blends them. */
struct DABDABA_API FDabdabaLookGrade
{
	/** Share of the sun's full strength, and the sky light's strength. */
	float SunScale = 1.f;
	float SkyScale = 1.f;
	FLinearColor SunTint = FLinearColor::White;
	float FogDensity = 0.02f;
	float FogFalloff = 0.2f;
	FLinearColor FogColour = FLinearColor(0.7f, 0.8f, 0.9f);
	/** Stops of exposure compensation. Exposure is manual, so a lamp never darkens the street. */
	float ExposureBias = 0.f;
	float Saturation = 1.f;
	float Contrast = 1.f;
	float Bloom = 0.2f;

	void AddWeighted(const FDabdabaLookGrade& Other, float Weight);
	static FDabdabaLookGrade Zero();
};

/** data/tables/look.json, presets: one row per time and weather of the Look bible, in the order of ELookPreset. */
USTRUCT()
struct DABDABA_API FDabdabaLookPresetRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Look") FString Id;
	UPROPERTY(EditAnywhere, Category = "Look") FString DisplayName;
	UPROPERTY(EditAnywhere, Category = "Look") float SunScale = 1.f;
	UPROPERTY(EditAnywhere, Category = "Look") float SkyScale = 1.f;
	UPROPERTY(EditAnywhere, Category = "Look") TArray<float> SunTint;
	UPROPERTY(EditAnywhere, Category = "Look") float FogDensity = 0.02f;
	UPROPERTY(EditAnywhere, Category = "Look") float FogFalloff = 0.2f;
	UPROPERTY(EditAnywhere, Category = "Look") TArray<float> FogColour;
	UPROPERTY(EditAnywhere, Category = "Look") float ExposureBias = 0.f;
	UPROPERTY(EditAnywhere, Category = "Look") float Saturation = 1.f;
	UPROPERTY(EditAnywhere, Category = "Look") float Contrast = 1.f;
	UPROPERTY(EditAnywhere, Category = "Look") float Bloom = 0.2f;
	UPROPERTY(EditAnywhere, Category = "Look") FString Lut;
	/** A moment in Mumbai that shows this preset, for the capture tool. */
	UPROPERTY(EditAnywhere, Category = "Look") float SampleHour = 12.f;
	UPROPERTY(EditAnywhere, Category = "Look") int32 SampleMonth = 1;
	UPROPERTY(EditAnywhere, Category = "Look") float SampleRain = 0.f;
	UPROPERTY(EditAnywhere, Category = "Look") float SampleHaze = 0.3f;

	FDabdabaLookGrade ToGrade() const;
};

/** look.json, eras: the light, air, palette and materials of one history chapter, at its real place and date. */
USTRUCT()
struct DABDABA_API FDabdabaLookEraRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Look") FString Id;
	UPROPERTY(EditAnywhere, Category = "Look") FString DisplayName;
	UPROPERTY(EditAnywhere, Category = "Look") FString HistoryMission;
	UPROPERTY(EditAnywhere, Category = "Look") float Latitude = 0.f;
	UPROPERTY(EditAnywhere, Category = "Look") float Longitude = 0.f;
	UPROPERTY(EditAnywhere, Category = "Look") int32 Month = 1;
	UPROPERTY(EditAnywhere, Category = "Look") int32 Day = 1;
	UPROPERTY(EditAnywhere, Category = "Look") float Hour = 12.f;
	UPROPERTY(EditAnywhere, Category = "Look") float Rain = 0.f;
	UPROPERTY(EditAnywhere, Category = "Look") float Haze = 0.f;
	UPROPERTY(EditAnywhere, Category = "Look") float SunScale = 1.f;
	UPROPERTY(EditAnywhere, Category = "Look") TArray<float> SunTint;
	UPROPERTY(EditAnywhere, Category = "Look") float FogDensity = 0.02f;
	UPROPERTY(EditAnywhere, Category = "Look") TArray<float> FogColour;
	UPROPERTY(EditAnywhere, Category = "Look") float ExposureBias = 0.f;
	UPROPERTY(EditAnywhere, Category = "Look") float Saturation = 1.f;
	UPROPERTY(EditAnywhere, Category = "Look") float Contrast = 1.f;
	UPROPERTY(EditAnywhere, Category = "Look") FString Lut;
	/** #RRGGBB colours that artists and the materials of the chapter use. */
	UPROPERTY(EditAnywhere, Category = "Look") TArray<FString> Palette;
	/** "slot=surface", for example "wall=fort_granite". */
	UPROPERTY(EditAnywhere, Category = "Look") TArray<FString> MaterialSwaps;

	FDabdabaLookGrade ToGrade() const;
	/** Surface for a swap slot, or an empty string. */
	FString FindSurface(const FString& Slot) const;
};

/**
 * The look of one history chapter. Artists who want more than the numbers in look.json make an asset of this class at
 * /Game/World/Look/Eras/DA_<era id>; until then the chapter loader builds one from the table row.
 */
UCLASS(BlueprintType)
class DABDABA_API UDabdabaEraLook : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Look") FDabdabaLookEraRow Look;

	/** The artists' asset, or one built from the table. Null for an unknown era. */
	static const UDabdabaEraLook* Find(UObject* WorldContext, FName EraId);
};

/** look.json, features: one switch with a value for each graphics tier. */
USTRUCT()
struct DABDABA_API FDabdabaLookFeatureRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Look") FString Id;
	UPROPERTY(EditAnywhere, Category = "Look") float Standard = 0.f;
	UPROPERTY(EditAnywhere, Category = "Look") float High = 0.f;
	UPROPERTY(EditAnywhere, Category = "Look") float Ultra = 0.f;
	UPROPERTY(EditAnywhere, Category = "Look") FString Note;
	/** Set for switches the engine owns: the device profile sets this console variable, and a data test compares them. */
	UPROPERTY(EditAnywhere, Category = "Look") FString Cvar;
};

/** look.json, skin: how light behaves on each skin tone of the character creator, and how common it is in a crowd. */
USTRUCT()
struct DABDABA_API FDabdabaLookSkinRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Look") FString Id;
	UPROPERTY(EditAnywhere, Category = "Look") int32 CrowdWeight = 1;
	UPROPERTY(EditAnywhere, Category = "Look") float Roughness = 0.45f;
	UPROPERTY(EditAnywhere, Category = "Look") TArray<float> ScatterTint;
	/** How much darker sun-exposed arms and necks are. */
	UPROPERTY(EditAnywhere, Category = "Look") float Tan = 0.1f;
	/** How much sweat lowers the roughness. */
	UPROPERTY(EditAnywhere, Category = "Look") float SweatGloss = 0.28f;
};

/** look.json, vehicle_dress: stickers and hanging things for a kind of vehicle. */
USTRUCT()
struct DABDABA_API FDabdabaLookVehicleDressRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Look") FString Id;
	UPROPERTY(EditAnywhere, Category = "Look") TArray<FString> Vehicles;
	UPROPERTY(EditAnywhere, Category = "Look") TArray<FString> Stickers;
	/** "accessory=Socket": the mesh /Game/World/Vehicles/Accessories/SM_<accessory> on a socket of the vehicle. */
	UPROPERTY(EditAnywhere, Category = "Look") TArray<FString> Accessories;
};

/** look.json, bookmarks: one of the 12 photo-match shots. */
USTRUCT()
struct DABDABA_API FDabdabaLookBookmarkRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Look") FString Id;
	UPROPERTY(EditAnywhere, Category = "Look") FString DisplayName;
	UPROPERTY(EditAnywhere, Category = "Look") int32 Number = 0;
	UPROPERTY(EditAnywhere, Category = "Look") FString Preset;
	UPROPERTY(EditAnywhere, Category = "Look") float Hour = 12.f;
	UPROPERTY(EditAnywhere, Category = "Look") int32 Month = 1;
	UPROPERTY(EditAnywhere, Category = "Look") float Rain = 0.f;
	UPROPERTY(EditAnywhere, Category = "Look") float Haze = 0.f;
	/** Wet ground without rain: the minutes after a shower. */
	UPROPERTY(EditAnywhere, Category = "Look") float Wet = 0.f;
	UPROPERTY(EditAnywhere, Category = "Look") float Latitude = 0.f;
	UPROPERTY(EditAnywhere, Category = "Look") float Longitude = 0.f;
	UPROPERTY(EditAnywhere, Category = "Look") FString Map;
	UPROPERTY(EditAnywhere, Category = "Look") FString Zone;
	UPROPERTY(EditAnywhere, Category = "Look") FString Era;
};

/** look.json, camera: a phone camera, not a film camera. */
USTRUCT()
struct DABDABA_API FDabdabaLookCameraRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Look") float FieldOfView = 69.f;
	UPROPERTY(EditAnywhere, Category = "Look") float InVehicleFieldOfView = 75.f;
	UPROPERTY(EditAnywhere, Category = "Look") float BloomThreshold = 1.2f;
	UPROPERTY(EditAnywhere, Category = "Look") float ChromaticAberration = 0.f;
	UPROPERTY(EditAnywhere, Category = "Look") float Vignette = 0.12f;
	UPROPERTY(EditAnywhere, Category = "Look") float FilmGrain = 0.08f;
	UPROPERTY(EditAnywhere, Category = "Look") float MotionBlur = 0.f;
	/** How long the light takes to settle when the weather turns. */
	UPROPERTY(EditAnywhere, Category = "Look") float PresetBlendSeconds = 8.f;
};

/** A place, date and weather that replaces Mumbai now: a history chapter, its site today, or a photo-match shot. */
struct DABDABA_API FDabdabaLookScene
{
	double LatitudeDeg = 0.0;
	double LongitudeDeg = 0.0;
	int32 Month = 1;
	int32 Day = 15;
	float Hour = 12.f;
	float Rain = 0.f;
	float Haze = 0.f;
	/** How wet the ground is, with or without rain. */
	float Wet = 0.f;
	/** Row of LookEras whose grade is used, or none for the presets. */
	FName Era;
};

DECLARE_LOG_CATEGORY_EXTERN(LogDabdabaLook, Log, All);

namespace DabdabaLookTables
{
	inline const FName Presets(TEXT("LookPresets"));
	inline const FName Eras(TEXT("LookEras"));
	inline const FName Features(TEXT("LookFeatures"));
	inline const FName Skin(TEXT("LookSkin"));
	inline const FName VehicleDress(TEXT("LookVehicleDress"));
	inline const FName Bookmarks(TEXT("LookBookmarks"));
	inline const FName Camera(TEXT("LookCamera"));
}
