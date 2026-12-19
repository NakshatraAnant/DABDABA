// Copyright Dabdaba project. All rights reserved.

#include "Character/DabdabaAppearance.h"

#include "Backend/DabdabaBackendJson.h"
#include "Backend/DabdabaBackendSubsystem.h"
#include "Backend/DabdabaServerBackendSubsystem.h"
#include "Character/DabdabaCharacter.h"
#include "Character/DabdabaCharacterData.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/DabdabaContentSubsystem.h"
#include "Dom/JsonObject.h"
#include "Engine/AssetManager.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "Look/DabdabaCharacterLookComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/DabdabaPlayerState.h"
#include "Net/UnrealNetwork.h"
#include "Rules/AncestorRules.h"

namespace
{
	constexpr int32 AppearanceSlotCount = dabdaba::rules::ClothingSlotCount;

	const FString KindFacePreset(TEXT("face_preset"));
	const FString KindSkinTone(TEXT("skin_tone"));
	const FString KindBodyType(TEXT("body_type"));
	const FString KindHair(TEXT("hair"));
	const FString KindHairColour(TEXT("hair_colour"));
	const FString KindFacialHair(TEXT("facial_hair"));
	const FString KindClothing(TEXT("clothing"));
	const FString KindTattoo(TEXT("tattoo"));
	const FString KindMarkShape(TEXT("mark_shape"));
	const FString KindMarkSite(TEXT("mark_site"));
	const FString KindVoice(TEXT("voice"));

	std::string AppearanceIdToStd(FName Name)
	{
		return Name.IsNone() ? std::string() : std::string(TCHAR_TO_UTF8(*Name.ToString()));
	}

	FName AppearanceIdFromStd(const std::string& Text)
	{
		return Text.empty() ? FName() : FName(UTF8_TO_TCHAR(Text.c_str()));
	}

	const FDabdabaAppearanceRow* FindOption(const UObject* Context, FName Id)
	{
		const UDabdabaContentSubsystem* Content = DabdabaCharacterData::GetContent(Context);
		return Content && !Id.IsNone() ? Content->FindRow<FDabdabaAppearanceRow>(DabdabaCharacterTables::Appearance, Id) : nullptr;
	}

	const FDabdabaAppearanceRow* OptionAt(const UObject* Context, const FString& Kind, int32 Index)
	{
		const TArray<const FDabdabaAppearanceRow*> Options = DabdabaCharacterData::GetAppearanceOptions(DabdabaCharacterData::GetContent(Context), Kind);
		return Options.IsValidIndex(Index) ? Options[Index] : nullptr;
	}

	FString SlotId(int32 Slot)
	{
		return UTF8_TO_TCHAR(dabdaba::rules::ClothingSlotName(static_cast<dabdaba::rules::EClothingSlot>(Slot)));
	}

	/** Morphs of a parameter row: "=low" follows values under the default, "=high" values above it. */
	void AddParameterMorphs(const FDabdabaAppearanceRow* Row, float Value, TMap<FName, float>& Out)
	{
		if (!Row)
		{
			return;
		}
		const float Span = Value < Row->DefaultValue ? Row->DefaultValue - Row->Min : Row->Max - Row->DefaultValue;
		const float Offset = Span > 0.f ? FMath::Clamp((Value - Row->DefaultValue) / Span, -1.f, 1.f) : 0.f;
		for (const FString& Entry : Row->Morphs)
		{
			FName Morph;
			float Direction = 0.f;
			if (DabdabaCharacterData::ParseMorph(Entry, Morph, Direction))
			{
				Out.FindOrAdd(Morph) += FMath::Max(0.f, Offset * Direction);
			}
		}
	}

	void AddOptionMorphs(const FDabdabaAppearanceRow* Row, TMap<FName, float>& Out)
	{
		if (!Row)
		{
			return;
		}
		for (const FString& Entry : Row->Morphs)
		{
			FName Morph;
			float Weight = 0.f;
			if (DabdabaCharacterData::ParseMorph(Entry, Morph, Weight))
			{
				Out.FindOrAdd(Morph) += Weight;
			}
		}
	}

	struct FMaterialValue
	{
		FName Parameter;
		FLinearColor Colour = FLinearColor::White;
		float Scalar = 0.f;
		bool bIsColour = false;
	};

	/** The skin materials draw the mark inside a texture rectangle. The face or the body gets it; the other gets zero. */
	void AddFamilyMark(const UObject* Context, const FDabdabaAppearance& Appearance, TArray<FMaterialValue>& Values)
	{
		namespace Story = dabdaba::rules::story;
		std::vector<Story::FMarkSite> Sites;
		for (const FDabdabaAppearanceRow* Row : DabdabaCharacterData::GetAppearanceOptions(DabdabaCharacterData::GetContent(Context), KindMarkSite))
		{
			Sites.push_back({AppearanceIdToStd(FName(*Row->Id)), std::string(TCHAR_TO_UTF8(*Row->Slot)), Row->MarkU, Row->MarkV, Row->MarkSize});
		}
		const FDabdabaAppearanceRow* Shape = FindOption(Context, Appearance.MarkShape);
		Story::FMarkSite Site;
		Story::FMarkRect Rect;
		const bool bPlaced = Shape && Story::PlaceMark(Sites, UDabdabaAppearanceLibrary::ToRules(Appearance), Site, Rect);
		const FLinearColor Drawn(static_cast<float>(Rect.MinU), static_cast<float>(Rect.MinV), static_cast<float>(Rect.MaxU), static_cast<float>(Rect.MaxV));
		for (const bool bFace : {true, false})
		{
			FMaterialValue& Value = Values.AddDefaulted_GetRef();
			Value.Parameter = bFace ? FName(TEXT("FamilyMarkFaceRect")) : FName(TEXT("FamilyMarkBodyRect"));
			Value.Colour = bPlaced && (Site.Part == "face") == bFace ? Drawn : FLinearColor(0.f, 0.f, 0.f, 0.f);
			Value.bIsColour = true;
		}
		// 0 draws nothing; otherwise the shape's cell in the mark atlas, counted from 1.
		FMaterialValue& Cell = Values.AddDefaulted_GetRef();
		Cell.Parameter = FName(TEXT("FamilyMarkShape"));
		Cell.Scalar = bPlaced ? static_cast<float>(Shape->Index + 1) : 0.f;
	}

	TArray<FMaterialValue> CollectMaterialValues(const UObject* Context, const FDabdabaAppearance& Appearance)
	{
		TArray<FMaterialValue> Values;
		const auto AddColour = [&Values](const FDabdabaAppearanceRow* Row)
		{
			if (Row && !Row->MaterialParam.IsEmpty())
			{
				FMaterialValue& Value = Values.AddDefaulted_GetRef();
				Value.Parameter = FName(*Row->MaterialParam);
				Value.Colour = UDabdabaAppearanceLibrary::GetOptionColour(*Row);
				Value.bIsColour = true;
			}
		};
		AddColour(OptionAt(Context, KindSkinTone, Appearance.SkinTone));
		AddColour(FindOption(Context, Appearance.HairColour));
		for (const FName Tattoo : Appearance.Tattoos)
		{
			// The skin material masks each tattoo with a scalar named after its row id.
			FMaterialValue& Value = Values.AddDefaulted_GetRef();
			Value.Parameter = Tattoo;
			Value.Scalar = 1.f;
		}
		AddFamilyMark(Context, Appearance, Values);
		return Values;
	}
}

// --- FDabdabaAppearance ---

FName FDabdabaAppearance::GetClothing(EDabdabaClothingSlot Slot) const
{
	const int32 Index = static_cast<int32>(Slot);
	return Clothing.IsValidIndex(Index) ? Clothing[Index] : FName();
}

void FDabdabaAppearance::SetClothing(EDabdabaClothingSlot Slot, FName ItemId)
{
	const int32 Index = static_cast<int32>(Slot);
	if (Index >= 0 && Index < AppearanceSlotCount)
	{
		Clothing.SetNum(AppearanceSlotCount);
		Clothing[Index] = ItemId;
	}
}

bool FDabdabaAppearance::operator==(const FDabdabaAppearance& Other) const
{
	return FacePreset == Other.FacePreset && SkinTone == Other.SkinTone && BodyType == Other.BodyType && HeightCm == Other.HeightCm
		&& WeightKg == Other.WeightKg && Hair == Other.Hair && HairColour == Other.HairColour && FacialHair == Other.FacialHair
		&& MarkShape == Other.MarkShape && MarkSite == Other.MarkSite && Voice == Other.Voice && Tattoos == Other.Tattoos && AgeLines == Other.AgeLines && FaceSliders == Other.FaceSliders && Clothing == Other.Clothing;
}

// --- Library ---

dabdaba::rules::FAppearance UDabdabaAppearanceLibrary::ToRules(const FDabdabaAppearance& In)
{
	dabdaba::rules::FAppearance Out;
	Out.FacePreset = In.FacePreset;
	Out.SkinTone = In.SkinTone;
	Out.BodyType = In.BodyType;
	Out.HeightCm = In.HeightCm;
	Out.WeightKg = In.WeightKg;
	Out.Hair = AppearanceIdToStd(In.Hair);
	Out.HairColour = AppearanceIdToStd(In.HairColour);
	Out.FacialHair = AppearanceIdToStd(In.FacialHair);
	Out.MarkShape = AppearanceIdToStd(In.MarkShape);
	Out.MarkSite = AppearanceIdToStd(In.MarkSite);
	Out.Voice = AppearanceIdToStd(In.Voice);
	for (const FName Tattoo : In.Tattoos)
	{
		Out.Tattoos.push_back(AppearanceIdToStd(Tattoo));
	}
	Out.AgeLines = In.AgeLines;
	for (const float Slider : In.FaceSliders)
	{
		Out.FaceSliders.push_back(Slider);
	}
	for (int32 Slot = 0; Slot < AppearanceSlotCount && Slot < In.Clothing.Num(); ++Slot)
	{
		Out.Clothing[static_cast<size_t>(Slot)] = AppearanceIdToStd(In.Clothing[Slot]);
	}
	return Out;
}

FDabdabaAppearance UDabdabaAppearanceLibrary::FromRules(const dabdaba::rules::FAppearance& In)
{
	FDabdabaAppearance Out;
	Out.FacePreset = In.FacePreset;
	Out.SkinTone = In.SkinTone;
	Out.BodyType = In.BodyType;
	Out.HeightCm = static_cast<float>(In.HeightCm);
	Out.WeightKg = static_cast<float>(In.WeightKg);
	Out.Hair = AppearanceIdFromStd(In.Hair);
	Out.HairColour = AppearanceIdFromStd(In.HairColour);
	Out.FacialHair = AppearanceIdFromStd(In.FacialHair);
	Out.MarkShape = AppearanceIdFromStd(In.MarkShape);
	Out.MarkSite = AppearanceIdFromStd(In.MarkSite);
	Out.Voice = AppearanceIdFromStd(In.Voice);
	for (const std::string& Tattoo : In.Tattoos)
	{
		Out.Tattoos.Add(AppearanceIdFromStd(Tattoo));
	}
	Out.AgeLines = static_cast<float>(In.AgeLines);
	for (const double Slider : In.FaceSliders)
	{
		Out.FaceSliders.Add(static_cast<float>(Slider));
	}
	for (const std::string& Item : In.Clothing)
	{
		Out.Clothing.Add(AppearanceIdFromStd(Item));
	}
	return Out;
}

bool UDabdabaAppearanceLibrary::ValidateAppearance(const UObject* WorldContext, const FDabdabaAppearance& Appearance, TArray<FString>& OutReasons)
{
	const UDabdabaContentSubsystem* Content = DabdabaCharacterData::GetContent(WorldContext);
	OutReasons.Reset();
	for (const std::string& Reason : dabdaba::rules::ValidateAppearance(ToRules(Appearance), DabdabaCharacterData::BuildAppearanceLimits(Content), DabdabaCharacterData::BuildAppearanceCatalog(Content)))
	{
		OutReasons.Add(UTF8_TO_TCHAR(Reason.c_str()));
	}
	return OutReasons.IsEmpty();
}

FDabdabaAppearance UDabdabaAppearanceLibrary::SanitizeAppearance(const UObject* WorldContext, const FDabdabaAppearance& Appearance)
{
	const UDabdabaContentSubsystem* Content = DabdabaCharacterData::GetContent(WorldContext);
	return FromRules(dabdaba::rules::SanitizeAppearance(ToRules(Appearance), DabdabaCharacterData::BuildAppearanceLimits(Content), DabdabaCharacterData::BuildAppearanceCatalog(Content)));
}

TArray<FDabdabaAppearanceRow> UDabdabaAppearanceLibrary::GetOptions(const UObject* WorldContext, const FString& Kind)
{
	TArray<FDabdabaAppearanceRow> Out;
	for (const FDabdabaAppearanceRow* Row : DabdabaCharacterData::GetAppearanceOptions(DabdabaCharacterData::GetContent(WorldContext), Kind))
	{
		Out.Add(*Row);
	}
	return Out;
}

FLinearColor UDabdabaAppearanceLibrary::GetOptionColour(const FDabdabaAppearanceRow& Option)
{
	dabdaba::rules::FRgb Rgb;
	if (!dabdaba::rules::ParseHexColour(TCHAR_TO_UTF8(*Option.Hex), Rgb))
	{
		return FLinearColor::White;
	}
	return FLinearColor(static_cast<float>(dabdaba::rules::SrgbToLinear(Rgb.R)), static_cast<float>(dabdaba::rules::SrgbToLinear(Rgb.G)), static_cast<float>(dabdaba::rules::SrgbToLinear(Rgb.B)), 1.f);
}

TArray<FName> UDabdabaAppearanceLibrary::GetFaceSliderNames(const UObject* WorldContext)
{
	TArray<FName> Names;
	for (const FDabdabaAppearanceRow* Row : DabdabaCharacterData::GetAppearanceOptions(DabdabaCharacterData::GetContent(WorldContext), KindFacePreset))
	{
		for (const FString& Entry : Row->Morphs)
		{
			FName Morph;
			float Weight = 0.f;
			if (DabdabaCharacterData::ParseMorph(Entry, Morph, Weight))
			{
				Names.AddUnique(Morph);
			}
		}
	}
	return Names;
}

FDabdabaAppearance UDabdabaAppearanceLibrary::MakeRandomAppearance(const UObject* WorldContext, int32 Seed)
{
	const UDabdabaContentSubsystem* Content = DabdabaCharacterData::GetContent(WorldContext);
	const dabdaba::rules::FAppearanceLimits Limits = DabdabaCharacterData::BuildAppearanceLimits(Content);
	FRandomStream Stream(Seed);
	const auto PickId = [&Stream, Content](const FString& Kind)
	{
		const TArray<const FDabdabaAppearanceRow*> Options = DabdabaCharacterData::GetAppearanceOptions(Content, Kind);
		return Options.IsEmpty() ? FName() : FName(*Options[Stream.RandRange(0, Options.Num() - 1)]->Id);
	};

	FDabdabaAppearance Out;
	Out.FacePreset = Stream.RandRange(0, FMath::Max(0, Limits.FacePresets - 1));
	Out.SkinTone = FMath::Clamp(UDabdabaCharacterLookComponent::PickCrowdTone(WorldContext, Stream.FRand()), 0, FMath::Max(0, Limits.SkinTones - 1));
	Out.BodyType = Stream.RandRange(0, FMath::Max(0, Limits.BodyTypes - 1));
	Out.HeightCm = Stream.FRandRange(static_cast<float>(Limits.HeightMinCm) + 5.f, static_cast<float>(Limits.HeightMaxCm) - 15.f);
	const float HeightM = Out.HeightCm / 100.f;
	Out.WeightKg = Stream.FRandRange(19.f, 28.f) * HeightM * HeightM;
	Out.Hair = PickId(KindHair);
	Out.HairColour = PickId(KindHairColour);
	Out.FacialHair = PickId(KindFacialHair);
	Out.MarkShape = PickId(KindMarkShape);
	Out.MarkSite = PickId(KindMarkSite);
	Out.Voice = PickId(KindVoice);
	Out.AgeLines = Stream.FRandRange(0.f, 0.5f);
	for (int32 Slot = 0; Slot < AppearanceSlotCount; ++Slot)
	{
		TArray<FName> Starters;
		for (const FDabdabaAppearanceRow* Row : DabdabaCharacterData::GetAppearanceOptions(Content, KindClothing))
		{
			if (Row->bStarter && Row->Slot == SlotId(Slot))
			{
				Starters.Add(FName(*Row->Id));
			}
		}
		Out.SetClothing(static_cast<EDabdabaClothingSlot>(Slot), Starters.IsEmpty() ? FName() : Starters[Stream.RandRange(0, Starters.Num() - 1)]);
	}
	return SanitizeAppearance(WorldContext, Out);
}

TSharedRef<FJsonObject> UDabdabaAppearanceLibrary::ToJson(const FDabdabaAppearance& In)
{
	const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
	const auto IdOrEmpty = [](FName Name) { return Name.IsNone() ? FString() : Name.ToString(); };
	Out->SetNumberField(TEXT("face_preset"), In.FacePreset);
	Out->SetNumberField(TEXT("skin_tone"), In.SkinTone);
	Out->SetNumberField(TEXT("body_type"), In.BodyType);
	Out->SetNumberField(TEXT("height_cm"), In.HeightCm);
	Out->SetNumberField(TEXT("weight_kg"), In.WeightKg);
	Out->SetStringField(TEXT("hair"), IdOrEmpty(In.Hair));
	Out->SetStringField(TEXT("hair_colour"), IdOrEmpty(In.HairColour));
	Out->SetStringField(TEXT("facial_hair"), IdOrEmpty(In.FacialHair));
	Out->SetStringField(TEXT("mark_shape"), IdOrEmpty(In.MarkShape));
	Out->SetStringField(TEXT("mark_site"), IdOrEmpty(In.MarkSite));
	Out->SetStringField(TEXT("voice"), IdOrEmpty(In.Voice));
	Out->SetNumberField(TEXT("age_lines"), In.AgeLines);

	TArray<TSharedPtr<FJsonValue>> Tattoos;
	for (const FName Tattoo : In.Tattoos)
	{
		Tattoos.Add(MakeShared<FJsonValueString>(Tattoo.ToString()));
	}
	Out->SetArrayField(TEXT("tattoos"), Tattoos);
	TArray<TSharedPtr<FJsonValue>> Sliders;
	for (const float Slider : In.FaceSliders)
	{
		Sliders.Add(MakeShared<FJsonValueNumber>(Slider));
	}
	Out->SetArrayField(TEXT("face_sliders"), Sliders);

	const TSharedRef<FJsonObject> Clothing = MakeShared<FJsonObject>();
	for (int32 Slot = 0; Slot < AppearanceSlotCount && Slot < In.Clothing.Num(); ++Slot)
	{
		if (!In.Clothing[Slot].IsNone())
		{
			Clothing->SetStringField(SlotId(Slot), In.Clothing[Slot].ToString());
		}
	}
	Out->SetObjectField(TEXT("clothing"), Clothing);
	return Out;
}

FDabdabaAppearance UDabdabaAppearanceLibrary::FromJson(const FJsonObject& Json)
{
	const auto IdOrNone = [&Json](const TCHAR* Field)
	{
		const FString Id = DabdabaBackendJson::GetString(Json, Field);
		// Longer names than any row id are junk; FName would also refuse them past 1023 characters.
		return Id.IsEmpty() || Id.Len() > 64 ? FName() : FName(*Id);
	};
	const FDabdabaAppearance Defaults;
	FDabdabaAppearance Out;
	Out.FacePreset = static_cast<int32>(FMath::Clamp<int64>(DabdabaBackendJson::GetInt64(Json, TEXT("face_preset")), 0, 255));
	Out.SkinTone = static_cast<int32>(FMath::Clamp<int64>(DabdabaBackendJson::GetInt64(Json, TEXT("skin_tone")), 0, 255));
	Out.BodyType = static_cast<int32>(FMath::Clamp<int64>(DabdabaBackendJson::GetInt64(Json, TEXT("body_type")), 0, 255));
	Out.HeightCm = static_cast<float>(DabdabaBackendJson::GetNumber(Json, TEXT("height_cm"), Defaults.HeightCm));
	Out.WeightKg = static_cast<float>(DabdabaBackendJson::GetNumber(Json, TEXT("weight_kg"), Defaults.WeightKg));
	Out.Hair = IdOrNone(TEXT("hair"));
	Out.HairColour = IdOrNone(TEXT("hair_colour"));
	Out.FacialHair = IdOrNone(TEXT("facial_hair"));
	Out.MarkShape = IdOrNone(TEXT("mark_shape"));
	Out.MarkSite = IdOrNone(TEXT("mark_site"));
	Out.Voice = IdOrNone(TEXT("voice"));
	Out.AgeLines = static_cast<float>(DabdabaBackendJson::GetNumber(Json, TEXT("age_lines")));

	const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
	if (Json.TryGetArrayField(TEXT("tattoos"), Values) && Values)
	{
		for (const TSharedPtr<FJsonValue>& Value : *Values)
		{
			FString Id;
			if (Value.IsValid() && Value->TryGetString(Id) && !Id.IsEmpty() && Id.Len() <= 64 && Out.Tattoos.Num() < 16)
			{
				Out.Tattoos.AddUnique(FName(*Id));
			}
		}
	}
	Values = nullptr;
	if (Json.TryGetArrayField(TEXT("face_sliders"), Values) && Values)
	{
		for (const TSharedPtr<FJsonValue>& Value : *Values)
		{
			double Number = 0.0;
			if (Value.IsValid() && Value->TryGetNumber(Number) && Out.FaceSliders.Num() < 64)
			{
				Out.FaceSliders.Add(static_cast<float>(Number));
			}
		}
	}
	Out.Clothing.SetNum(AppearanceSlotCount);
	if (const TSharedPtr<FJsonObject> Clothing = DabdabaBackendJson::GetObject(Json, TEXT("clothing")))
	{
		for (int32 Slot = 0; Slot < AppearanceSlotCount; ++Slot)
		{
			const FString Id = DabdabaBackendJson::GetString(*Clothing, SlotId(Slot));
			Out.Clothing[Slot] = Id.IsEmpty() || Id.Len() > 64 ? FName() : FName(*Id);
		}
	}
	return Out;
}

// --- Component ---

UDabdabaAppearanceComponent::UDabdabaAppearanceComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
	Appearance.Clothing.SetNum(AppearanceSlotCount);
}

void UDabdabaAppearanceComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UDabdabaAppearanceComponent, Appearance);
}

void UDabdabaAppearanceComponent::BeginPlay()
{
	Super::BeginPlay();
	ApplyToMeshes();
}

void UDabdabaAppearanceComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	for (TPair<FName, TSharedPtr<FStreamableHandle>>& Load : Loads)
	{
		if (Load.Value.IsValid())
		{
			Load.Value->CancelHandle();
		}
	}
	Loads.Reset();
	WantedAssets.Reset();
	Super::EndPlay(EndPlayReason);
}

void UDabdabaAppearanceComponent::SetAppearance(const FDabdabaAppearance& NewAppearance)
{
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		Appearance = UDabdabaAppearanceLibrary::SanitizeAppearance(this, NewAppearance);
		ApplyToMeshes();
		OnAppearanceChanged.Broadcast();
	}
}

void UDabdabaAppearanceComponent::SetStoryAppearance(const FDabdabaAppearance& NewAppearance)
{
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		Appearance = NewAppearance;
		OnRep_Appearance();
	}
}

void UDabdabaAppearanceComponent::PreviewAppearance(const FDabdabaAppearance& NewAppearance)
{
	Appearance = UDabdabaAppearanceLibrary::SanitizeAppearance(this, NewAppearance);
	ApplyToMeshes();
	OnAppearanceChanged.Broadcast();
}

void UDabdabaAppearanceComponent::ServerEquipClothing_Implementation(EDabdabaClothingSlot Slot, FName ItemId)
{
	const ADabdabaCharacter* Character = Cast<ADabdabaCharacter>(GetOwner());
	const ADabdabaPlayerState* PlayerState = Character ? Character->GetDabdabaPlayerState() : nullptr;
	if (!PlayerState || static_cast<int32>(Slot) >= AppearanceSlotCount || Character->IsDowned())
	{
		return;
	}
	if (!ItemId.IsNone())
	{
		const FDabdabaAppearanceRow* Row = FindOption(this, ItemId);
		if (!Row || Row->Kind != KindClothing || Row->Slot != SlotId(static_cast<int32>(Slot)))
		{
			UE_LOG(LogDabdabaCharacter, Log, TEXT("%s may not wear %s."), *PlayerState->GetCharacterId(), *ItemId.ToString());
			return;
		}
		if (!PlayerState->OwnsClothing(ItemId))
		{
			// Shops and the store sell through Nakama, so something bought a moment ago is not in this server's list yet.
			RefreshWardrobeAndEquip(Slot, ItemId);
			return;
		}
	}
	FDabdabaAppearance Updated = Appearance;
	Updated.SetClothing(Slot, ItemId);
	SetAppearance(Updated);
}

void UDabdabaAppearanceComponent::RefreshWardrobeAndEquip(EDabdabaClothingSlot Slot, FName ItemId)
{
	constexpr double RefreshIntervalSeconds = 5.0;
	const UWorld* World = GetWorld();
	const ADabdabaCharacter* Character = Cast<ADabdabaCharacter>(GetOwner());
	const ADabdabaPlayerState* PlayerState = Character ? Character->GetDabdabaPlayerState() : nullptr;
	UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	UDabdabaServerBackendSubsystem* Backend = GameInstance ? GameInstance->GetSubsystem<UDabdabaServerBackendSubsystem>() : nullptr;
	if (!PlayerState || !Backend || !Backend->IsConfigured() || World->GetTimeSeconds() < NextWardrobeRefresh)
	{
		return;
	}
	NextWardrobeRefresh = World->GetTimeSeconds() + RefreshIntervalSeconds;

	const FString CharacterId = PlayerState->GetCharacterId();
	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("character_id"), CharacterId);
	Backend->CallServerRpc(TEXT("srv_inventory_list"), Payload, FDabdabaRpcComplete::CreateWeakLambda(this, [this, CharacterId, Slot, ItemId](const FDabdabaRpcResult& Result)
	{
		const ADabdabaCharacter* Body = Cast<ADabdabaCharacter>(GetOwner());
		ADabdabaPlayerState* State = Body ? Body->GetDabdabaPlayerState() : nullptr;
		const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
		if (!State || State->GetCharacterId() != CharacterId || !Result.bOk || !Result.Payload.IsValid() || !Result.Payload->TryGetArrayField(TEXT("wardrobe"), Items))
		{
			return;
		}
		TArray<FName> Owned;
		for (const TSharedPtr<FJsonValue>& Item : *Items)
		{
			FString Id;
			if (Item.IsValid() && Item->TryGetString(Id) && !Id.IsEmpty())
			{
				Owned.AddUnique(FName(*Id));
			}
		}
		State->SetWardrobe(Owned);
		if (State->OwnsClothing(ItemId))
		{
			ServerEquipClothing_Implementation(Slot, ItemId);
		}
	}));
}

bool UDabdabaAppearanceComponent::IsWearingHelmet() const
{
	const FDabdabaAppearanceRow* Row = FindOption(this, Appearance.GetClothing(EDabdabaClothingSlot::Head));
	return Row && Row->bIsHelmet;
}

void UDabdabaAppearanceComponent::OnRep_Appearance()
{
	ApplyToMeshes();
	OnAppearanceChanged.Broadcast();
}

USkeletalMeshComponent* UDabdabaAppearanceComponent::GetBody() const
{
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	return Character ? Character->GetMesh() : nullptr;
}

void UDabdabaAppearanceComponent::ApplyToMeshes()
{
	USkeletalMeshComponent* Body = GetBody();
	if (!Body || IsRunningDedicatedServer())
	{
		return;
	}
	const FDabdabaAppearanceRow* HeightRow = FindOption(this, TEXT("param_height_cm"));
	const float ReferenceHeight = HeightRow && HeightRow->DefaultValue > 0.f ? HeightRow->DefaultValue : 170.f;
	Body->SetRelativeScale3D(FVector(Appearance.HeightCm / ReferenceHeight));

	// The body type's own mesh, when the data names one; otherwise the Blueprint's mesh stays.
	const FDabdabaAppearanceRow* BodyRow = OptionAt(this, KindBodyType, Appearance.BodyType);
	if (BodyRow && !BodyRow->Asset.IsEmpty())
	{
		LoadPart(TEXT("body"), BodyRow->Asset);
	}
	const FDabdabaAppearanceRow* FaceRow = OptionAt(this, KindFacePreset, Appearance.FacePreset);
	LoadPart(TEXT("face"), FaceRow ? FaceRow->Asset : FString());
	const FDabdabaAppearanceRow* HairRow = FindOption(this, Appearance.Hair);
	LoadPart(TEXT("hair"), HairRow ? HairRow->Asset : FString());
	const FDabdabaAppearanceRow* BeardRow = FindOption(this, Appearance.FacialHair);
	LoadPart(TEXT("facial_hair"), BeardRow ? BeardRow->Asset : FString());
	for (int32 Slot = 0; Slot < AppearanceSlotCount; ++Slot)
	{
		const FDabdabaAppearanceRow* Item = FindOption(this, Appearance.GetClothing(static_cast<EDabdabaClothingSlot>(Slot)));
		LoadPart(FName(*SlotId(Slot)), Item ? Item->Asset : FString());
	}

	// Every skeletal mesh of the actor, so a MetaHuman's separate face and body components both follow.
	TInlineComponentArray<USkeletalMeshComponent*> Meshes(GetOwner());
	for (USkeletalMeshComponent* Mesh : Meshes)
	{
		ApplyMorphs(Mesh);
		ApplyMaterials(Mesh);
	}
}

void UDabdabaAppearanceComponent::ApplyMorphs(USkeletalMeshComponent* Mesh) const
{
	TMap<FName, float> Weights;
	AddOptionMorphs(OptionAt(this, KindFacePreset, Appearance.FacePreset), Weights);
	AddOptionMorphs(OptionAt(this, KindBodyType, Appearance.BodyType), Weights);
	const TArray<FName> SliderNames = UDabdabaAppearanceLibrary::GetFaceSliderNames(this);
	for (int32 Index = 0; Index < SliderNames.Num() && Index < Appearance.FaceSliders.Num(); ++Index)
	{
		Weights.FindOrAdd(SliderNames[Index]) += Appearance.FaceSliders[Index];
	}
	AddParameterMorphs(FindOption(this, TEXT("param_height_cm")), Appearance.HeightCm, Weights);
	AddParameterMorphs(FindOption(this, TEXT("param_weight_kg")), Appearance.WeightKg, Weights);
	AddParameterMorphs(FindOption(this, TEXT("param_age_lines")), Appearance.AgeLines, Weights);

	Mesh->ClearMorphTargets();
	for (const TPair<FName, float>& Weight : Weights)
	{
		Mesh->SetMorphTarget(Weight.Key, FMath::Clamp(Weight.Value, -1.f, 1.f), false);
	}
}

void UDabdabaAppearanceComponent::ApplyMaterials(USkeletalMeshComponent* Mesh) const
{
	const TArray<FMaterialValue> Values = CollectMaterialValues(this, Appearance);
	TArray<FName> AllTattoos;
	for (const FDabdabaAppearanceRow* Row : DabdabaCharacterData::GetAppearanceOptions(DabdabaCharacterData::GetContent(this), KindTattoo))
	{
		AllTattoos.Add(FName(*Row->Id));
	}
	for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
	{
		UMaterialInterface* Material = Mesh->GetMaterial(Slot);
		if (!Material)
		{
			continue;
		}
		// A dynamic instance only where the material knows one of the parameters; the others keep batching.
		UMaterialInstanceDynamic* Dynamic = Cast<UMaterialInstanceDynamic>(Material);
		const auto GetDynamic = [&Dynamic, Mesh, Slot]()
		{
			if (!Dynamic)
			{
				Dynamic = Mesh->CreateDynamicMaterialInstance(Slot);
			}
			return Dynamic;
		};
		for (const FName Tattoo : AllTattoos)
		{
			float Current = 0.f;
			if (Material->GetScalarParameterValue(FHashedMaterialParameterInfo(Tattoo), Current) && Current != 0.f && GetDynamic())
			{
				Dynamic->SetScalarParameterValue(Tattoo, 0.f);
			}
		}
		for (const FMaterialValue& Value : Values)
		{
			FLinearColor Colour;
			float Scalar = 0.f;
			if (Value.bIsColour && Material->GetVectorParameterValue(FHashedMaterialParameterInfo(Value.Parameter), Colour) && GetDynamic())
			{
				Dynamic->SetVectorParameterValue(Value.Parameter, Value.Colour);
			}
			else if (!Value.bIsColour && Material->GetScalarParameterValue(FHashedMaterialParameterInfo(Value.Parameter), Scalar) && GetDynamic())
			{
				Dynamic->SetScalarParameterValue(Value.Parameter, Value.Scalar);
			}
		}
	}
}

USkeletalMeshComponent* UDabdabaAppearanceComponent::FindOrAddPart(FName PartName)
{
	if (PartName == TEXT("body"))
	{
		return GetBody();
	}
	if (const TObjectPtr<USkeletalMeshComponent>* Existing = Parts.Find(PartName))
	{
		return Existing->Get();
	}
	USkeletalMeshComponent* Body = GetBody();
	if (!Body)
	{
		return nullptr;
	}
	USkeletalMeshComponent* Part = NewObject<USkeletalMeshComponent>(GetOwner(), MakeUniqueObjectName(GetOwner(), USkeletalMeshComponent::StaticClass(), PartName));
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetupAttachment(Body);
	Part->RegisterComponent();
	// One skeleton update for the whole body: clothing copies the body's pose.
	Part->SetLeaderPoseComponent(Body);
	Part->bUseAttachParentBound = true;
	Parts.Add(PartName, Part);
	return Part;
}

void UDabdabaAppearanceComponent::LoadPart(FName PartName, const FString& AssetPath)
{
	const FSoftObjectPath Path(AssetPath);
	if (const FSoftObjectPath* Wanted = WantedAssets.Find(PartName); Wanted && *Wanted == Path)
	{
		return;
	}
	WantedAssets.Add(PartName, Path);
	if (Path.IsNull())
	{
		if (const TObjectPtr<USkeletalMeshComponent>* Existing = Parts.Find(PartName))
		{
			(*Existing)->SetSkeletalMeshAsset(nullptr);
		}
		return;
	}
	if (Path.ResolveObject())
	{
		OnPartLoaded(PartName, Path);
		return;
	}
	Loads.Add(PartName, UAssetManager::GetStreamableManager().RequestAsyncLoad(Path, FStreamableDelegate::CreateUObject(this, &UDabdabaAppearanceComponent::OnPartLoaded, PartName, Path)));
}

void UDabdabaAppearanceComponent::OnPartLoaded(FName PartName, FSoftObjectPath Path)
{
	const FSoftObjectPath* Wanted = WantedAssets.Find(PartName);
	if (!Wanted || *Wanted != Path)
	{
		return;
	}
	USkeletalMesh* Mesh = Cast<USkeletalMesh>(Path.ResolveObject());
	if (!Mesh)
	{
		UE_LOG(LogDabdabaCharacter, Warning, TEXT("Appearance asset %s for %s is missing or not a skeletal mesh."), *Path.ToString(), *PartName.ToString());
		return;
	}
	if (USkeletalMeshComponent* Part = FindOrAddPart(PartName))
	{
		Part->SetSkeletalMeshAsset(Mesh);
		ApplyMorphs(Part);
		ApplyMaterials(Part);
	}
}

// --- Creator ---

UDabdabaCharacterCreator* UDabdabaCharacterCreator::CreateCharacterCreator(UObject* WorldContext)
{
	UDabdabaCharacterCreator* Creator = NewObject<UDabdabaCharacterCreator>(WorldContext ? WorldContext : GetTransientPackage());
	Creator->Context = WorldContext;
	return Creator;
}

namespace
{
	UDabdabaBackendSubsystem* GetClientBackend(const UObject* Context)
	{
		const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(Context, EGetWorldErrorMode::ReturnNull) : nullptr;
		UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		return GameInstance ? GameInstance->GetSubsystem<UDabdabaBackendSubsystem>() : nullptr;
	}

	FString CheckNameLength(const UObject* Context, const FString& Name)
	{
		const FDabdabaCharacterEconomyRow& Economy = DabdabaCharacterData::GetEconomy(DabdabaCharacterData::GetContent(Context));
		const int32 Length = Name.TrimStartAndEnd().Len();
		return Length < Economy.CharactersNameMinLength ? TEXT("name_too_short") : Length > Economy.CharactersNameMaxLength ? TEXT("name_too_long") : TEXT("");
	}
}

void UDabdabaCharacterCreator::CheckName(const FString& Name, const FString& ServerId)
{
	const FString Problem = CheckNameLength(Context.Get(), Name);
	UDabdabaBackendSubsystem* Backend = GetClientBackend(Context.Get());
	if (!Problem.IsEmpty() || !Backend)
	{
		OnNameChecked.Broadcast(false, Problem.IsEmpty() ? FString(TEXT("offline")) : Problem);
		return;
	}
	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("name"), Name.TrimStartAndEnd());
	if (!ServerId.IsEmpty())
	{
		Payload->SetStringField(TEXT("server_id"), ServerId);
	}
	TWeakObjectPtr<UDabdabaCharacterCreator> WeakThis(this);
	Backend->CallRpc(TEXT("name_check"), Payload, FDabdabaRpcComplete::CreateLambda([WeakThis](const FDabdabaRpcResult& Result)
	{
		if (UDabdabaCharacterCreator* Self = WeakThis.Get())
		{
			const bool bFree = Result.bOk && Result.Payload.IsValid() && DabdabaBackendJson::GetBool(*Result.Payload, TEXT("ok"));
			const FString Reason = Result.bOk && Result.Payload.IsValid() ? DabdabaBackendJson::GetString(*Result.Payload, TEXT("reason")) : Result.Reason;
			Self->OnNameChecked.Broadcast(bFree, Reason);
		}
	}));
}

void UDabdabaCharacterCreator::CreateCharacter(int32 Slot, const FString& Name, const FString& ServerId, const FDabdabaAppearance& NewAppearance)
{
	if (bCreating)
	{
		return;
	}
	FString Problem = CheckNameLength(Context.Get(), Name);
	TArray<FString> Reasons;
	if (Problem.IsEmpty() && !UDabdabaAppearanceLibrary::ValidateAppearance(Context.Get(), NewAppearance, Reasons))
	{
		Problem = Reasons[0];
	}
	UDabdabaBackendSubsystem* Backend = GetClientBackend(Context.Get());
	if (Problem.IsEmpty() && !Backend)
	{
		Problem = TEXT("offline");
	}
	if (!Problem.IsEmpty())
	{
		OnCharacterCreated.Broadcast(false, FString(), Problem);
		return;
	}
	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetNumberField(TEXT("slot"), Slot);
	Payload->SetStringField(TEXT("name"), Name.TrimStartAndEnd());
	Payload->SetStringField(TEXT("server_id"), ServerId);
	Payload->SetObjectField(TEXT("appearance"), UDabdabaAppearanceLibrary::ToJson(NewAppearance));
	bCreating = true;
	TWeakObjectPtr<UDabdabaCharacterCreator> WeakThis(this);
	Backend->CallRpc(TEXT("character_create"), Payload, FDabdabaRpcComplete::CreateLambda([WeakThis](const FDabdabaRpcResult& Result)
	{
		UDabdabaCharacterCreator* Self = WeakThis.Get();
		if (!Self)
		{
			return;
		}
		Self->bCreating = false;
		const TSharedPtr<FJsonObject> Character = Result.Payload.IsValid() ? DabdabaBackendJson::GetObject(*Result.Payload, TEXT("character")) : nullptr;
		Self->OnCharacterCreated.Broadcast(Result.bOk && Character.IsValid(), Character.IsValid() ? DabdabaBackendJson::GetString(*Character, TEXT("id")) : FString(), Result.Reason);
	}));
}
