// Copyright Dabdaba project. All rights reserved.

#pragma once

#include "Character/DabdabaCharacterTypes.h"
#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Rules/AppearanceRules.h"

#include "DabdabaAppearance.generated.h"

class FJsonObject;
class UMaterialInstanceDynamic;
class USkeletalMesh;
class USkeletalMeshComponent;
struct FStreamableHandle;

/** How a character looks. Every id refers to a row of data/tables/appearance.json; assets are named there too. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaAppearance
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
	/** The family birthmark: every ancestor in the story carries it in the same place. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance") FName MarkShape;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance") FName MarkSite;
	/** One of the four hero voice sets. It also decides the hero's grammatical gender in Hindi. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance") FName Voice;
	/** 0 (smooth) to 1 (deep lines). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance") float AgeLines = 0.f;
	/** Fine adjustments on top of the face preset, -1..1, in the order of GetFaceSliderNames. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance") TArray<float> FaceSliders;
	/** Worn item per EDabdabaClothingSlot; None means nothing in that slot. Always 8 entries after sanitising. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Appearance") TArray<FName> Clothing;

	FName GetClothing(EDabdabaClothingSlot Slot) const;
	void SetClothing(EDabdabaClothingSlot Slot, FName ItemId);

	bool operator==(const FDabdabaAppearance& Other) const;
	bool operator!=(const FDabdabaAppearance& Other) const { return !(*this == Other); }
};

/** Validation, JSON and creator-screen helpers. */
UCLASS()
class DABDABA_API UDabdabaAppearanceLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** True when the appearance may be saved. OutReasons holds stable ids ("height_range", "unknown_hair", ...). */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Appearance", meta = (WorldContext = "WorldContext"))
	static bool ValidateAppearance(const UObject* WorldContext, const FDabdabaAppearance& Appearance, TArray<FString>& OutReasons);

	/** Clamps and replaces anything invalid, so a character can always be drawn. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Appearance", meta = (WorldContext = "WorldContext"))
	static FDabdabaAppearance SanitizeAppearance(const UObject* WorldContext, const FDabdabaAppearance& Appearance);

	/** Creator options of one kind ("face_preset", "skin_tone", "hair", "clothing", ...), in display order. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Appearance", meta = (WorldContext = "WorldContext"))
	static TArray<FDabdabaAppearanceRow> GetOptions(const UObject* WorldContext, const FString& Kind);

	/** Skin, hair or swatch colour of an option's hex value (sRGB in, linear out). */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Appearance")
	static FLinearColor GetOptionColour(const FDabdabaAppearanceRow& Option);

	/** A random valid face for the creator's shuffle button. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Appearance", meta = (WorldContext = "WorldContext"))
	static FDabdabaAppearance MakeRandomAppearance(const UObject* WorldContext, int32 Seed);

	/** Morph names the face sliders move, in slider order: every morph the face presets use, in data order. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Appearance", meta = (WorldContext = "WorldContext"))
	static TArray<FName> GetFaceSliderNames(const UObject* WorldContext);

	static TSharedRef<FJsonObject> ToJson(const FDabdabaAppearance& Appearance);
	static FDabdabaAppearance FromJson(const FJsonObject& Json);
	static dabdaba::rules::FAppearance ToRules(const FDabdabaAppearance& Appearance);
	static FDabdabaAppearance FromRules(const dabdaba::rules::FAppearance& Appearance);
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FDabdabaAppearanceEvent);

/**
 * Replicates the appearance and applies it to the character's meshes: morph targets by name, material parameters by
 * name, one skeletal mesh component per clothing slot following the body's pose. All names and assets come from
 * appearance.json, so MetaHuman bodies and wardrobe pieces are plugged in without code changes. Rows without an asset
 * draw nothing for that slot.
 */
UCLASS(ClassGroup = (Dabdaba), meta = (BlueprintSpawnableComponent))
class DABDABA_API UDabdabaAppearanceComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDabdabaAppearanceComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Appearance")
	const FDabdabaAppearance& GetAppearance() const { return Appearance; }

	/** Server: replaces the whole appearance (sanitised first). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Dabdaba|Appearance")
	void SetAppearance(const FDabdabaAppearance& NewAppearance);

	/** Server: a look from the game's own data, such as an ancestor of the family. Keeps a child's height and period clothes,
	 *  which the creator's limits would take away, so it must never be given anything a client sent. */
	void SetStoryAppearance(const FDabdabaAppearance& NewAppearance);

	/** Wears an owned item (None takes the slot off). The server checks the slot and the wardrobe. */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Dabdaba|Appearance")
	void ServerEquipClothing(EDabdabaClothingSlot Slot, FName ItemId);

	/** Creator preview on a client: draws an appearance on this actor without replicating anything. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Appearance")
	void PreviewAppearance(const FDabdabaAppearance& NewAppearance);

	/** True when the item in the head slot is a helmet (crash injuries, helmet e-challans). */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Appearance")
	bool IsWearingHelmet() const;

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Appearance")
	FDabdabaAppearanceEvent OnAppearanceChanged;

protected:
	UFUNCTION()
	void OnRep_Appearance();

private:
	/** Server: asks Nakama what the character owns now, then tries the item once more. */
	void RefreshWardrobeAndEquip(EDabdabaClothingSlot Slot, FName ItemId);

	void ApplyToMeshes();
	void ApplyMorphs(USkeletalMeshComponent* Mesh) const;
	void ApplyMaterials(USkeletalMeshComponent* Mesh) const;
	void LoadPart(FName PartName, const FString& AssetPath);
	void OnPartLoaded(FName PartName, FSoftObjectPath Path);
	USkeletalMeshComponent* GetBody() const;
	USkeletalMeshComponent* FindOrAddPart(FName PartName);

	UPROPERTY(ReplicatedUsing = OnRep_Appearance)
	FDabdabaAppearance Appearance;

	/** Mesh components for hair, facial hair and the clothing slots, by part name. */
	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<USkeletalMeshComponent>> Parts;

	/** Latest asset wanted per part, so a slow load never overwrites a newer choice. */
	TMap<FName, FSoftObjectPath> WantedAssets;
	TMap<FName, TSharedPtr<FStreamableHandle>> Loads;

	/** Server: limits how often a client can make this server ask Nakama. */
	double NextWardrobeRefresh = 0.0;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FDabdabaNameCheckEvent, bool, bAvailable, const FString&, Reason);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FDabdabaCharacterCreatedEvent, bool, bSuccess, const FString&, CharacterId, const FString&, Reason);

/** The creator screen's link to Nakama: checks a name and creates the character. Owned by the screen widget. */
UCLASS(BlueprintType)
class DABDABA_API UDabdabaCharacterCreator : public UObject
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Creator", meta = (WorldContext = "WorldContext"))
	static UDabdabaCharacterCreator* CreateCharacterCreator(UObject* WorldContext);

	/** Local length check, then name_check. ServerId also checks that the name is free in that city. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Creator")
	void CheckName(const FString& Name, const FString& ServerId);

	/** Validates the appearance locally, then calls character_create. Nakama checks everything again. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Creator")
	void CreateCharacter(int32 Slot, const FString& Name, const FString& ServerId, const FDabdabaAppearance& NewAppearance);

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Creator")
	FDabdabaNameCheckEvent OnNameChecked;

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Creator")
	FDabdabaCharacterCreatedEvent OnCharacterCreated;

private:
	TWeakObjectPtr<UObject> Context;
	bool bCreating = false;
};
