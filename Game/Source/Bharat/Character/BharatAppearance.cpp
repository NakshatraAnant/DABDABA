// Copyright Bharat project. All rights reserved.

#include "Character/BharatAppearance.h"

#include "Backend/BharatBackendJson.h"
#include "Backend/BharatBackendSubsystem.h"
#include "Backend/BharatServerBackendSubsystem.h"
#include "Character/BharatCharacter.h"
#include "Character/BharatCharacterData.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/BharatContentSubsystem.h"
#include "Dom/JsonObject.h"
#include "Engine/AssetManager.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/BharatPlayerState.h"
#include "Net/UnrealNetwork.h"

namespace
{
	constexpr int32 AppearanceSlotCount = bharat::rules::ClothingSlotCount;

	const FString KindFacePreset(TEXT("face_preset"));
	const FString KindSkinTone(TEXT("skin_tone"));
	const FString KindBodyType(TEXT("body_type"));
	const FString KindHair(TEXT("hair"));
	const FString KindHairColour(TEXT("hair_colour"));
	const FString KindFacialHair(TEXT("facial_hair"));
	const FString KindClothing(TEXT("clothing"));
	const FString KindTattoo(TEXT("tattoo"));

	std::string AppearanceIdToStd(FName Name)
	{
		return Name.IsNone() ? std::string() : std::string(TCHAR_TO_UTF8(*Name.ToString()));
	}

	FName AppearanceIdFromStd(const std::string& Text)
	{
		return Text.empty() ? FName() : FName(UTF8_TO_TCHAR(Text.c_str()));
	}

	const FBharatAppearanceRow* FindOption(const UObject* Context, FName Id)
	{
		const UBharatContentSubsystem* Content = BharatCharacterData::GetContent(Context);
		return Content && !Id.IsNone() ? Content->FindRow<FBharatAppearanceRow>(BharatCharacterTables::Appearance, Id) : nullptr;
	}

	const FBharatAppearanceRow* OptionAt(const UObject* Context, const FString& Kind, int32 Index)
	{
		const TArray<const FBharatAppearanceRow*> Options = BharatCharacterData::GetAppearanceOptions(BharatCharacterData::GetContent(Context), Kind);
		return Options.IsValidIndex(Index) ? Options[Index] : nullptr;
	}

	FString SlotId(int32 Slot)
	{
		return UTF8_TO_TCHAR(bharat::rules::ClothingSlotName(static_cast<bharat::rules::EClothingSlot>(Slot)));
	}

	/** Morphs of a parameter row: "=low" follows values under the default, "=high" values above it. */
	void AddParameterMorphs(const FBharatAppearanceRow* Row, float Value, TMap<FName, float>& Out)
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
			if (BharatCharacterData::ParseMorph(Entry, Morph, Direction))
			{
				Out.FindOrAdd(Morph) += FMath::Max(0.f, Offset * Direction);
			}
		}
	}

	void AddOptionMorphs(const FBharatAppearanceRow* Row, TMap<FName, float>& Out)
	{
		if (!Row)
		{
			return;
		}
		for (const FString& Entry : Row->Morphs)
		{
			FName Morph;
			float Weight = 0.f;
			if (BharatCharacterData::ParseMorph(Entry, Morph, Weight))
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

	TArray<FMaterialValue> CollectMaterialValues(const UObject* Context, const FBharatAppearance& Appearance)
	{
		TArray<FMaterialValue> Values;
		const auto AddColour = [&Values](const FBharatAppearanceRow* Row)
		{
			if (Row && !Row->MaterialParam.IsEmpty())
			{
				FMaterialValue& Value = Values.AddDefaulted_GetRef();
				Value.Parameter = FName(*Row->MaterialParam);
				Value.Colour = UBharatAppearanceLibrary::GetOptionColour(*Row);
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
		return Values;
	}
}

// --- FBharatAppearance ---

FName FBharatAppearance::GetClothing(EBharatClothingSlot Slot) const
{
	const int32 Index = static_cast<int32>(Slot);
	return Clothing.IsValidIndex(Index) ? Clothing[Index] : FName();
}

void FBharatAppearance::SetClothing(EBharatClothingSlot Slot, FName ItemId)
{
	const int32 Index = static_cast<int32>(Slot);
	if (Index >= 0 && Index < AppearanceSlotCount)
	{
		Clothing.SetNum(AppearanceSlotCount);
		Clothing[Index] = ItemId;
	}
}

bool FBharatAppearance::operator==(const FBharatAppearance& Other) const
{
	return FacePreset == Other.FacePreset && SkinTone == Other.SkinTone && BodyType == Other.BodyType && HeightCm == Other.HeightCm
		&& WeightKg == Other.WeightKg && Hair == Other.Hair && HairColour == Other.HairColour && FacialHair == Other.FacialHair
		&& Tattoos == Other.Tattoos && AgeLines == Other.AgeLines && FaceSliders == Other.FaceSliders && Clothing == Other.Clothing;
}

// --- Library ---

bharat::rules::FAppearance UBharatAppearanceLibrary::ToRules(const FBharatAppearance& In)
{
	bharat::rules::FAppearance Out;
	Out.FacePreset = In.FacePreset;
	Out.SkinTone = In.SkinTone;
	Out.BodyType = In.BodyType;
	Out.HeightCm = In.HeightCm;
	Out.WeightKg = In.WeightKg;
	Out.Hair = AppearanceIdToStd(In.Hair);
	Out.HairColour = AppearanceIdToStd(In.HairColour);
	Out.FacialHair = AppearanceIdToStd(In.FacialHair);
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

FBharatAppearance UBharatAppearanceLibrary::FromRules(const bharat::rules::FAppearance& In)
{
	FBharatAppearance Out;
	Out.FacePreset = In.FacePreset;
	Out.SkinTone = In.SkinTone;
	Out.BodyType = In.BodyType;
	Out.HeightCm = static_cast<float>(In.HeightCm);
	Out.WeightKg = static_cast<float>(In.WeightKg);
	Out.Hair = AppearanceIdFromStd(In.Hair);
	Out.HairColour = AppearanceIdFromStd(In.HairColour);
	Out.FacialHair = AppearanceIdFromStd(In.FacialHair);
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

bool UBharatAppearanceLibrary::ValidateAppearance(const UObject* WorldContext, const FBharatAppearance& Appearance, TArray<FString>& OutReasons)
{
	const UBharatContentSubsystem* Content = BharatCharacterData::GetContent(WorldContext);
	OutReasons.Reset();
	for (const std::string& Reason : bharat::rules::ValidateAppearance(ToRules(Appearance), BharatCharacterData::BuildAppearanceLimits(Content), BharatCharacterData::BuildAppearanceCatalog(Content)))
	{
		OutReasons.Add(UTF8_TO_TCHAR(Reason.c_str()));
	}
	return OutReasons.IsEmpty();
}

FBharatAppearance UBharatAppearanceLibrary::SanitizeAppearance(const UObject* WorldContext, const FBharatAppearance& Appearance)
{
	const UBharatContentSubsystem* Content = BharatCharacterData::GetContent(WorldContext);
	return FromRules(bharat::rules::SanitizeAppearance(ToRules(Appearance), BharatCharacterData::BuildAppearanceLimits(Content), BharatCharacterData::BuildAppearanceCatalog(Content)));
}

TArray<FBharatAppearanceRow> UBharatAppearanceLibrary::GetOptions(const UObject* WorldContext, const FString& Kind)
{
	TArray<FBharatAppearanceRow> Out;
	for (const FBharatAppearanceRow* Row : BharatCharacterData::GetAppearanceOptions(BharatCharacterData::GetContent(WorldContext), Kind))
	{
		Out.Add(*Row);
	}
	return Out;
}

FLinearColor UBharatAppearanceLibrary::GetOptionColour(const FBharatAppearanceRow& Option)
{
	bharat::rules::FRgb Rgb;
	if (!bharat::rules::ParseHexColour(TCHAR_TO_UTF8(*Option.Hex), Rgb))
	{
		return FLinearColor::White;
	}
	return FLinearColor(static_cast<float>(bharat::rules::SrgbToLinear(Rgb.R)), static_cast<float>(bharat::rules::SrgbToLinear(Rgb.G)), static_cast<float>(bharat::rules::SrgbToLinear(Rgb.B)), 1.f);
}

TArray<FName> UBharatAppearanceLibrary::GetFaceSliderNames(const UObject* WorldContext)
{
	TArray<FName> Names;
	for (const FBharatAppearanceRow* Row : BharatCharacterData::GetAppearanceOptions(BharatCharacterData::GetContent(WorldContext), KindFacePreset))
	{
		for (const FString& Entry : Row->Morphs)
		{
			FName Morph;
			float Weight = 0.f;
			if (BharatCharacterData::ParseMorph(Entry, Morph, Weight))
			{
				Names.AddUnique(Morph);
			}
		}
	}
	return Names;
}

FBharatAppearance UBharatAppearanceLibrary::MakeRandomAppearance(const UObject* WorldContext, int32 Seed)
{
	const UBharatContentSubsystem* Content = BharatCharacterData::GetContent(WorldContext);
	const bharat::rules::FAppearanceLimits Limits = BharatCharacterData::BuildAppearanceLimits(Content);
	FRandomStream Stream(Seed);
	const auto PickId = [&Stream, Content](const FString& Kind)
	{
		const TArray<const FBharatAppearanceRow*> Options = BharatCharacterData::GetAppearanceOptions(Content, Kind);
		return Options.IsEmpty() ? FName() : FName(*Options[Stream.RandRange(0, Options.Num() - 1)]->Id);
	};

	FBharatAppearance Out;
	Out.FacePreset = Stream.RandRange(0, FMath::Max(0, Limits.FacePresets - 1));
	Out.SkinTone = Stream.RandRange(0, FMath::Max(0, Limits.SkinTones - 1));
	Out.BodyType = Stream.RandRange(0, FMath::Max(0, Limits.BodyTypes - 1));
	Out.HeightCm = Stream.FRandRange(static_cast<float>(Limits.HeightMinCm) + 5.f, static_cast<float>(Limits.HeightMaxCm) - 15.f);
	const float HeightM = Out.HeightCm / 100.f;
	Out.WeightKg = Stream.FRandRange(19.f, 28.f) * HeightM * HeightM;
	Out.Hair = PickId(KindHair);
	Out.HairColour = PickId(KindHairColour);
	Out.FacialHair = PickId(KindFacialHair);
	Out.AgeLines = Stream.FRandRange(0.f, 0.5f);
	for (int32 Slot = 0; Slot < AppearanceSlotCount; ++Slot)
	{
		TArray<FName> Starters;
		for (const FBharatAppearanceRow* Row : BharatCharacterData::GetAppearanceOptions(Content, KindClothing))
		{
			if (Row->bStarter && Row->Slot == SlotId(Slot))
			{
				Starters.Add(FName(*Row->Id));
			}
		}
		Out.SetClothing(static_cast<EBharatClothingSlot>(Slot), Starters.IsEmpty() ? FName() : Starters[Stream.RandRange(0, Starters.Num() - 1)]);
	}
	return SanitizeAppearance(WorldContext, Out);
}

TSharedRef<FJsonObject> UBharatAppearanceLibrary::ToJson(const FBharatAppearance& In)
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

FBharatAppearance UBharatAppearanceLibrary::FromJson(const FJsonObject& Json)
{
	const auto IdOrNone = [&Json](const TCHAR* Field)
	{
		const FString Id = BharatBackendJson::GetString(Json, Field);
		// Longer names than any row id are junk; FName would also refuse them past 1023 characters.
		return Id.IsEmpty() || Id.Len() > 64 ? FName() : FName(*Id);
	};
	const FBharatAppearance Defaults;
	FBharatAppearance Out;
	Out.FacePreset = static_cast<int32>(FMath::Clamp<int64>(BharatBackendJson::GetInt64(Json, TEXT("face_preset")), 0, 255));
	Out.SkinTone = static_cast<int32>(FMath::Clamp<int64>(BharatBackendJson::GetInt64(Json, TEXT("skin_tone")), 0, 255));
	Out.BodyType = static_cast<int32>(FMath::Clamp<int64>(BharatBackendJson::GetInt64(Json, TEXT("body_type")), 0, 255));
	Out.HeightCm = static_cast<float>(BharatBackendJson::GetNumber(Json, TEXT("height_cm"), Defaults.HeightCm));
	Out.WeightKg = static_cast<float>(BharatBackendJson::GetNumber(Json, TEXT("weight_kg"), Defaults.WeightKg));
	Out.Hair = IdOrNone(TEXT("hair"));
	Out.HairColour = IdOrNone(TEXT("hair_colour"));
	Out.FacialHair = IdOrNone(TEXT("facial_hair"));
	Out.AgeLines = static_cast<float>(BharatBackendJson::GetNumber(Json, TEXT("age_lines")));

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
	if (const TSharedPtr<FJsonObject> Clothing = BharatBackendJson::GetObject(Json, TEXT("clothing")))
	{
		for (int32 Slot = 0; Slot < AppearanceSlotCount; ++Slot)
		{
			const FString Id = BharatBackendJson::GetString(*Clothing, SlotId(Slot));
			Out.Clothing[Slot] = Id.IsEmpty() || Id.Len() > 64 ? FName() : FName(*Id);
		}
	}
	return Out;
}

// --- Component ---

UBharatAppearanceComponent::UBharatAppearanceComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
	Appearance.Clothing.SetNum(AppearanceSlotCount);
}

void UBharatAppearanceComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UBharatAppearanceComponent, Appearance);
}

void UBharatAppearanceComponent::BeginPlay()
{
	Super::BeginPlay();
	ApplyToMeshes();
}

void UBharatAppearanceComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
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

void UBharatAppearanceComponent::SetAppearance(const FBharatAppearance& NewAppearance)
{
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		Appearance = UBharatAppearanceLibrary::SanitizeAppearance(this, NewAppearance);
		ApplyToMeshes();
		OnAppearanceChanged.Broadcast();
	}
}

void UBharatAppearanceComponent::PreviewAppearance(const FBharatAppearance& NewAppearance)
{
	Appearance = UBharatAppearanceLibrary::SanitizeAppearance(this, NewAppearance);
	ApplyToMeshes();
	OnAppearanceChanged.Broadcast();
}

void UBharatAppearanceComponent::ServerEquipClothing_Implementation(EBharatClothingSlot Slot, FName ItemId)
{
	const ABharatCharacter* Character = Cast<ABharatCharacter>(GetOwner());
	const ABharatPlayerState* PlayerState = Character ? Character->GetBharatPlayerState() : nullptr;
	if (!PlayerState || static_cast<int32>(Slot) >= AppearanceSlotCount || Character->IsDowned())
	{
		return;
	}
	if (!ItemId.IsNone())
	{
		const FBharatAppearanceRow* Row = FindOption(this, ItemId);
		if (!Row || Row->Kind != KindClothing || Row->Slot != SlotId(static_cast<int32>(Slot)))
		{
			UE_LOG(LogBharatCharacter, Log, TEXT("%s may not wear %s."), *PlayerState->GetCharacterId(), *ItemId.ToString());
			return;
		}
		if (!PlayerState->OwnsClothing(ItemId))
		{
			// Shops and the store sell through Nakama, so something bought a moment ago is not in this server's list yet.
			RefreshWardrobeAndEquip(Slot, ItemId);
			return;
		}
	}
	FBharatAppearance Updated = Appearance;
	Updated.SetClothing(Slot, ItemId);
	SetAppearance(Updated);
}

void UBharatAppearanceComponent::RefreshWardrobeAndEquip(EBharatClothingSlot Slot, FName ItemId)
{
	constexpr double RefreshIntervalSeconds = 5.0;
	const UWorld* World = GetWorld();
	const ABharatCharacter* Character = Cast<ABharatCharacter>(GetOwner());
	const ABharatPlayerState* PlayerState = Character ? Character->GetBharatPlayerState() : nullptr;
	UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	UBharatServerBackendSubsystem* Backend = GameInstance ? GameInstance->GetSubsystem<UBharatServerBackendSubsystem>() : nullptr;
	if (!PlayerState || !Backend || !Backend->IsConfigured() || World->GetTimeSeconds() < NextWardrobeRefresh)
	{
		return;
	}
	NextWardrobeRefresh = World->GetTimeSeconds() + RefreshIntervalSeconds;

	const FString CharacterId = PlayerState->GetCharacterId();
	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("character_id"), CharacterId);
	Backend->CallServerRpc(TEXT("srv_inventory_list"), Payload, FBharatRpcComplete::CreateWeakLambda(this, [this, CharacterId, Slot, ItemId](const FBharatRpcResult& Result)
	{
		const ABharatCharacter* Body = Cast<ABharatCharacter>(GetOwner());
		ABharatPlayerState* State = Body ? Body->GetBharatPlayerState() : nullptr;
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

bool UBharatAppearanceComponent::IsWearingHelmet() const
{
	const FBharatAppearanceRow* Row = FindOption(this, Appearance.GetClothing(EBharatClothingSlot::Head));
	return Row && Row->bIsHelmet;
}

void UBharatAppearanceComponent::OnRep_Appearance()
{
	ApplyToMeshes();
	OnAppearanceChanged.Broadcast();
}

USkeletalMeshComponent* UBharatAppearanceComponent::GetBody() const
{
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	return Character ? Character->GetMesh() : nullptr;
}

void UBharatAppearanceComponent::ApplyToMeshes()
{
	USkeletalMeshComponent* Body = GetBody();
	if (!Body || IsRunningDedicatedServer())
	{
		return;
	}
	const FBharatAppearanceRow* HeightRow = FindOption(this, TEXT("param_height_cm"));
	const float ReferenceHeight = HeightRow && HeightRow->DefaultValue > 0.f ? HeightRow->DefaultValue : 170.f;
	Body->SetRelativeScale3D(FVector(Appearance.HeightCm / ReferenceHeight));

	// The body type's own mesh, when the data names one; otherwise the Blueprint's mesh stays.
	const FBharatAppearanceRow* BodyRow = OptionAt(this, KindBodyType, Appearance.BodyType);
	if (BodyRow && !BodyRow->Asset.IsEmpty())
	{
		LoadPart(TEXT("body"), BodyRow->Asset);
	}
	const FBharatAppearanceRow* FaceRow = OptionAt(this, KindFacePreset, Appearance.FacePreset);
	LoadPart(TEXT("face"), FaceRow ? FaceRow->Asset : FString());
	const FBharatAppearanceRow* HairRow = FindOption(this, Appearance.Hair);
	LoadPart(TEXT("hair"), HairRow ? HairRow->Asset : FString());
	const FBharatAppearanceRow* BeardRow = FindOption(this, Appearance.FacialHair);
	LoadPart(TEXT("facial_hair"), BeardRow ? BeardRow->Asset : FString());
	for (int32 Slot = 0; Slot < AppearanceSlotCount; ++Slot)
	{
		const FBharatAppearanceRow* Item = FindOption(this, Appearance.GetClothing(static_cast<EBharatClothingSlot>(Slot)));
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

void UBharatAppearanceComponent::ApplyMorphs(USkeletalMeshComponent* Mesh) const
{
	TMap<FName, float> Weights;
	AddOptionMorphs(OptionAt(this, KindFacePreset, Appearance.FacePreset), Weights);
	AddOptionMorphs(OptionAt(this, KindBodyType, Appearance.BodyType), Weights);
	const TArray<FName> SliderNames = UBharatAppearanceLibrary::GetFaceSliderNames(this);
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

void UBharatAppearanceComponent::ApplyMaterials(USkeletalMeshComponent* Mesh) const
{
	const TArray<FMaterialValue> Values = CollectMaterialValues(this, Appearance);
	TArray<FName> AllTattoos;
	for (const FBharatAppearanceRow* Row : BharatCharacterData::GetAppearanceOptions(BharatCharacterData::GetContent(this), KindTattoo))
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

USkeletalMeshComponent* UBharatAppearanceComponent::FindOrAddPart(FName PartName)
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

void UBharatAppearanceComponent::LoadPart(FName PartName, const FString& AssetPath)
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
	Loads.Add(PartName, UAssetManager::GetStreamableManager().RequestAsyncLoad(Path, FStreamableDelegate::CreateUObject(this, &UBharatAppearanceComponent::OnPartLoaded, PartName, Path)));
}

void UBharatAppearanceComponent::OnPartLoaded(FName PartName, FSoftObjectPath Path)
{
	const FSoftObjectPath* Wanted = WantedAssets.Find(PartName);
	if (!Wanted || *Wanted != Path)
	{
		return;
	}
	USkeletalMesh* Mesh = Cast<USkeletalMesh>(Path.ResolveObject());
	if (!Mesh)
	{
		UE_LOG(LogBharatCharacter, Warning, TEXT("Appearance asset %s for %s is missing or not a skeletal mesh."), *Path.ToString(), *PartName.ToString());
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

UBharatCharacterCreator* UBharatCharacterCreator::CreateCharacterCreator(UObject* WorldContext)
{
	UBharatCharacterCreator* Creator = NewObject<UBharatCharacterCreator>(WorldContext ? WorldContext : GetTransientPackage());
	Creator->Context = WorldContext;
	return Creator;
}

namespace
{
	UBharatBackendSubsystem* GetClientBackend(const UObject* Context)
	{
		const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(Context, EGetWorldErrorMode::ReturnNull) : nullptr;
		UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		return GameInstance ? GameInstance->GetSubsystem<UBharatBackendSubsystem>() : nullptr;
	}

	FString CheckNameLength(const UObject* Context, const FString& Name)
	{
		const FBharatCharacterEconomyRow& Economy = BharatCharacterData::GetEconomy(BharatCharacterData::GetContent(Context));
		const int32 Length = Name.TrimStartAndEnd().Len();
		return Length < Economy.CharactersNameMinLength ? TEXT("name_too_short") : Length > Economy.CharactersNameMaxLength ? TEXT("name_too_long") : TEXT("");
	}
}

void UBharatCharacterCreator::CheckName(const FString& Name, const FString& ServerId)
{
	const FString Problem = CheckNameLength(Context.Get(), Name);
	UBharatBackendSubsystem* Backend = GetClientBackend(Context.Get());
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
	TWeakObjectPtr<UBharatCharacterCreator> WeakThis(this);
	Backend->CallRpc(TEXT("name_check"), Payload, FBharatRpcComplete::CreateLambda([WeakThis](const FBharatRpcResult& Result)
	{
		if (UBharatCharacterCreator* Self = WeakThis.Get())
		{
			const bool bFree = Result.bOk && Result.Payload.IsValid() && BharatBackendJson::GetBool(*Result.Payload, TEXT("ok"));
			const FString Reason = Result.bOk && Result.Payload.IsValid() ? BharatBackendJson::GetString(*Result.Payload, TEXT("reason")) : Result.Reason;
			Self->OnNameChecked.Broadcast(bFree, Reason);
		}
	}));
}

void UBharatCharacterCreator::CreateCharacter(int32 Slot, const FString& Name, const FString& ServerId, const FBharatAppearance& NewAppearance)
{
	if (bCreating)
	{
		return;
	}
	FString Problem = CheckNameLength(Context.Get(), Name);
	TArray<FString> Reasons;
	if (Problem.IsEmpty() && !UBharatAppearanceLibrary::ValidateAppearance(Context.Get(), NewAppearance, Reasons))
	{
		Problem = Reasons[0];
	}
	UBharatBackendSubsystem* Backend = GetClientBackend(Context.Get());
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
	Payload->SetObjectField(TEXT("appearance"), UBharatAppearanceLibrary::ToJson(NewAppearance));
	bCreating = true;
	TWeakObjectPtr<UBharatCharacterCreator> WeakThis(this);
	Backend->CallRpc(TEXT("character_create"), Payload, FBharatRpcComplete::CreateLambda([WeakThis](const FBharatRpcResult& Result)
	{
		UBharatCharacterCreator* Self = WeakThis.Get();
		if (!Self)
		{
			return;
		}
		Self->bCreating = false;
		const TSharedPtr<FJsonObject> Character = Result.Payload.IsValid() ? BharatBackendJson::GetObject(*Result.Payload, TEXT("character")) : nullptr;
		Self->OnCharacterCreated.Broadcast(Result.bOk && Character.IsValid(), Character.IsValid() ? BharatBackendJson::GetString(*Character, TEXT("id")) : FString(), Result.Reason);
	}));
}
