// Copyright Bharat project. All rights reserved.

#pragma once

#include "Character/BharatCharacterTypes.h"
#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Rules/AppearanceRules.h"

#include "BharatAppearance.generated.h"

class FJsonObject;
class UMaterialInstanceDynamic;
class USkeletalMesh;
class USkeletalMeshComponent;
struct FStreamableHandle;

/** How a character looks. Every id refers to a row of data/tables/appearance.json; assets are named there too. */
USTRUCT(BlueprintType)
struct BHARAT_API FBharatAppearance
{
	GENERATED_BODY()

	/** 0-based index into the 24 face presets. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance") int32 FacePreset = 0;
	/** 0-based index into the 12 skin tones. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance") int32 SkinTone = 0;
	/** 0-based index into the 4 body types. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance") int32 BodyType = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance") float HeightCm = 170.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance") float WeightKg = 65.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance") FName Hair;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance") FName HairColour;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance") FName FacialHair;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance") TArray<FName> Tattoos;
	/** 0 (smooth) to 1 (deep lines). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance") float AgeLines = 0.f;
	/** Fine adjustments on top of the face preset, -1..1, in the order of GetFaceSliderNames. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance") TArray<float> FaceSliders;
	/** Worn item per EBharatClothingSlot; None means nothing in that slot. Always 8 entries after sanitising. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance") TArray<FName> Clothing;

	FName GetClothing(EBharatClothingSlot Slot) const;
	void SetClothing(EBharatClothingSlot Slot, FName ItemId);

	bool operator==(const FBharatAppearance& Other) const;
	bool operator!=(const FBharatAppearance& Other) const { return !(*this == Other); }
};

/** Validation, JSON and creator-screen helpers. */
UCLASS()
class BHARAT_API UBharatAppearanceLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** True when the appearance may be saved. OutReasons holds stable ids ("height_range", "unknown_hair", ...). */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Appearance", meta = (WorldContext = "WorldContext"))
	static bool ValidateAppearance(const UObject* WorldContext, const FBharatAppearance& Appearance, TArray<FString>& OutReasons);

	/** Clamps and replaces anything invalid, so a character can always be drawn. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Appearance", meta = (WorldContext = "WorldContext"))
	static FBharatAppearance SanitizeAppearance(const UObject* WorldContext, const FBharatAppearance& Appearance);

	/** Creator options of one kind ("face_preset", "skin_tone", "hair", "clothing", ...), in display order. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Appearance", meta = (WorldContext = "WorldContext"))
	static TArray<FBharatAppearanceRow> GetOptions(const UObject* WorldContext, const FString& Kind);

	/** Skin, hair or swatch colour of an option's hex value (sRGB in, linear out). */
	UFUNCTION(BlueprintPure, Category = "Bharat|Appearance")
	static FLinearColor GetOptionColour(const FBharatAppearanceRow& Option);

	/** A random valid face for the creator's shuffle button. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Appearance", meta = (WorldContext = "WorldContext"))
	static FBharatAppearance MakeRandomAppearance(const UObject* WorldContext, int32 Seed);

	/** Morph names the face sliders move, in slider order: every morph the face presets use, in data order. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Appearance", meta = (WorldContext = "WorldContext"))
	static TArray<FName> GetFaceSliderNames(const UObject* WorldContext);

	static TSharedRef<FJsonObject> ToJson(const FBharatAppearance& Appearance);
	static FBharatAppearance FromJson(const FJsonObject& Json);
	static bharat::rules::FAppearance ToRules(const FBharatAppearance& Appearance);
	static FBharatAppearance FromRules(const bharat::rules::FAppearance& Appearance);
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FBharatAppearanceEvent);

/**
 * Replicates the appearance and applies it to the character's meshes: morph targets by name, material parameters by
 * name, one skeletal mesh component per clothing slot following the body's pose. All names and assets come from
 * appearance.json, so MetaHuman bodies and wardrobe pieces are plugged in without code changes. Rows without an asset
 * draw nothing for that slot.
 */
UCLASS(ClassGroup = (Bharat), meta = (BlueprintSpawnableComponent))
class BHARAT_API UBharatAppearanceComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBharatAppearanceComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(BlueprintPure, Category = "Bharat|Appearance")
	const FBharatAppearance& GetAppearance() const { return Appearance; }

	/** Server: replaces the whole appearance (sanitised first). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Bharat|Appearance")
	void SetAppearance(const FBharatAppearance& NewAppearance);

	/** Wears an owned item (None takes the slot off). The server checks the slot and the wardrobe. */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Bharat|Appearance")
	void ServerEquipClothing(EBharatClothingSlot Slot, FName ItemId);

	/** Creator preview on a client: draws an appearance on this actor without replicating anything. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Appearance")
	void PreviewAppearance(const FBharatAppearance& NewAppearance);

	/** True when the item in the head slot is a helmet (crash injuries, helmet e-challans). */
	UFUNCTION(BlueprintPure, Category = "Bharat|Appearance")
	bool IsWearingHelmet() const;

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Appearance")
	FBharatAppearanceEvent OnAppearanceChanged;

protected:
	UFUNCTION()
	void OnRep_Appearance();

private:
	/** Server: asks Nakama what the character owns now, then tries the item once more. */
	void RefreshWardrobeAndEquip(EBharatClothingSlot Slot, FName ItemId);

	void ApplyToMeshes();
	void ApplyMorphs(USkeletalMeshComponent* Mesh) const;
	void ApplyMaterials(USkeletalMeshComponent* Mesh) const;
	void LoadPart(FName PartName, const FString& AssetPath);
	void OnPartLoaded(FName PartName, FSoftObjectPath Path);
	USkeletalMeshComponent* GetBody() const;
	USkeletalMeshComponent* FindOrAddPart(FName PartName);

	UPROPERTY(ReplicatedUsing = OnRep_Appearance)
	FBharatAppearance Appearance;

	/** Mesh components for hair, facial hair and the clothing slots, by part name. */
	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<USkeletalMeshComponent>> Parts;

	/** Latest asset wanted per part, so a slow load never overwrites a newer choice. */
	TMap<FName, FSoftObjectPath> WantedAssets;
	TMap<FName, TSharedPtr<FStreamableHandle>> Loads;

	/** Server: limits how often a client can make this server ask Nakama. */
	double NextWardrobeRefresh = 0.0;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBharatNameCheckEvent, bool, bAvailable, const FString&, Reason);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FBharatCharacterCreatedEvent, bool, bSuccess, const FString&, CharacterId, const FString&, Reason);

/** The creator screen's link to Nakama: checks a name and creates the character. Owned by the screen widget. */
UCLASS(BlueprintType)
class BHARAT_API UBharatCharacterCreator : public UObject
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Bharat|Creator", meta = (WorldContext = "WorldContext"))
	static UBharatCharacterCreator* CreateCharacterCreator(UObject* WorldContext);

	/** Local length check, then name_check. ServerId also checks that the name is free in that city. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Creator")
	void CheckName(const FString& Name, const FString& ServerId);

	/** Validates the appearance locally, then calls character_create. Nakama checks everything again. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Creator")
	void CreateCharacter(int32 Slot, const FString& Name, const FString& ServerId, const FBharatAppearance& NewAppearance);

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Creator")
	FBharatNameCheckEvent OnNameChecked;

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Creator")
	FBharatCharacterCreatedEvent OnCharacterCreated;

private:
	TWeakObjectPtr<UObject> Context;
	bool bCreating = false;
};
