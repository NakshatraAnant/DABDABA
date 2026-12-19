// Copyright DABDABA. All rights reserved.

#include "Look/DabdabaLookTypes.h"

#include "Core/DabdabaContentSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Misc/PackageName.h"

DEFINE_LOG_CATEGORY(LogDabdabaLook);

DABDABA_REGISTER_CONTENT_TABLE("LookPresets", FDabdabaLookPresetRow, "LookPresets.json");
DABDABA_REGISTER_CONTENT_TABLE("LookEras", FDabdabaLookEraRow, "LookEras.json");
DABDABA_REGISTER_CONTENT_TABLE("LookFeatures", FDabdabaLookFeatureRow, "LookFeatures.json");
DABDABA_REGISTER_CONTENT_TABLE("LookSkin", FDabdabaLookSkinRow, "LookSkin.json");
DABDABA_REGISTER_CONTENT_TABLE("LookVehicleDress", FDabdabaLookVehicleDressRow, "LookVehicleDress.json");
DABDABA_REGISTER_CONTENT_TABLE("LookBookmarks", FDabdabaLookBookmarkRow, "LookBookmarks.json");
DABDABA_REGISTER_CONTENT_TABLE("LookCamera", FDabdabaLookCameraRow, "LookCamera.json");

namespace DabdabaLookTypesPrivate
{
	FLinearColor ToColour(const TArray<float>& Values)
	{
		return Values.Num() == 3 ? FLinearColor(Values[0], Values[1], Values[2]) : FLinearColor::White;
	}

	template <typename TRow>
	FDabdabaLookGrade Common(const TRow& Row)
	{
		FDabdabaLookGrade Out;
		Out.SunScale = Row.SunScale;
		Out.SunTint = ToColour(Row.SunTint);
		Out.FogDensity = Row.FogDensity;
		Out.FogColour = ToColour(Row.FogColour);
		Out.ExposureBias = Row.ExposureBias;
		Out.Saturation = Row.Saturation;
		Out.Contrast = Row.Contrast;
		return Out;
	}
}

FDabdabaLookGrade FDabdabaLookGrade::Zero()
{
	FDabdabaLookGrade Out;
	Out.SunScale = Out.SkyScale = Out.FogDensity = Out.FogFalloff = Out.ExposureBias = Out.Saturation = Out.Contrast = Out.Bloom = 0.f;
	Out.SunTint = Out.FogColour = FLinearColor(0.f, 0.f, 0.f, 0.f);
	return Out;
}

void FDabdabaLookGrade::AddWeighted(const FDabdabaLookGrade& Other, float Weight)
{
	SunScale += Other.SunScale * Weight;
	SkyScale += Other.SkyScale * Weight;
	SunTint += Other.SunTint * Weight;
	FogDensity += Other.FogDensity * Weight;
	FogFalloff += Other.FogFalloff * Weight;
	FogColour += Other.FogColour * Weight;
	ExposureBias += Other.ExposureBias * Weight;
	Saturation += Other.Saturation * Weight;
	Contrast += Other.Contrast * Weight;
	Bloom += Other.Bloom * Weight;
}

FDabdabaLookGrade FDabdabaLookPresetRow::ToGrade() const
{
	FDabdabaLookGrade Out = DabdabaLookTypesPrivate::Common(*this);
	Out.SkyScale = SkyScale;
	Out.FogFalloff = FogFalloff;
	Out.Bloom = Bloom;
	return Out;
}

FDabdabaLookGrade FDabdabaLookEraRow::ToGrade() const
{
	return DabdabaLookTypesPrivate::Common(*this);
}

FString FDabdabaLookEraRow::FindSurface(const FString& Slot) const
{
	for (const FString& Swap : MaterialSwaps)
	{
		FString Name;
		FString Surface;
		if (Swap.Split(TEXT("="), &Name, &Surface) && Name == Slot)
		{
			return Surface;
		}
	}
	return FString();
}

const UDabdabaEraLook* UDabdabaEraLook::Find(UObject* WorldContext, FName EraId)
{
	const FString Path = FString::Printf(TEXT("/Game/World/Look/Eras/DA_%s.DA_%s"), *EraId.ToString(), *EraId.ToString());
	if (FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(Path)))
	{
		if (const UDabdabaEraLook* Made = LoadObject<UDabdabaEraLook>(nullptr, *Path))
		{
			return Made;
		}
	}
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const UGameInstance* Game = World ? World->GetGameInstance() : nullptr;
	const UDabdabaContentSubsystem* Content = Game ? Game->GetSubsystem<UDabdabaContentSubsystem>() : nullptr;
	const FDabdabaLookEraRow* Row = Content ? Content->FindRow<FDabdabaLookEraRow>(DabdabaLookTables::Eras, EraId) : nullptr;
	if (!Row)
	{
		return nullptr;
	}
	UDabdabaEraLook* Built = NewObject<UDabdabaEraLook>(WorldContext);
	Built->Look = *Row;
	return Built;
}
