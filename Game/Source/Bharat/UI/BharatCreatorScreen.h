// The character creator: body, face, skin, hair, clothes and name (design/mockups/Creator.dc.html).

#pragma once

#include "Character/BharatAppearance.h"
#include "CoreMinimal.h"
#include "UI/BharatScreen.h"
#include "BharatCreatorScreen.generated.h"

class ABharatCharacter;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;

/** A character on a small stage, filmed into a texture, so any screen can show it and turn it round. */
UCLASS()
class BHARAT_API UBharatCharacterPreview : public UObject
{
	GENERATED_BODY()

public:
	/** Spawns the character far below the map. Does nothing without a game world. */
	void Start(UWorld* World);
	void Stop();
	void Show(const FBharatAppearance& Appearance);
	void Turn(float Degrees);
	UTextureRenderTarget2D* GetPicture() const { return Picture; }

private:
	UPROPERTY() TObjectPtr<ABharatCharacter> Character;
	UPROPERTY() TObjectPtr<AActor> Stage;
	UPROPERTY() TObjectPtr<USceneCaptureComponent2D> Camera;
	UPROPERTY() TObjectPtr<UTextureRenderTarget2D> Picture;
};

UENUM()
enum class EBharatCreatorTab : uint8
{
	Body,
	Face,
	Skin,
	Hair,
	Clothes
};

UCLASS()
class BHARAT_API UBharatCreatorScreen : public UBharatScreen
{
	GENERATED_BODY()

public:
	virtual void OnShown() override;
	virtual void OnClosed() override;

	/** Length and spacing only. The server also checks words and uniqueness. */
	static bool IsNameShapeOk(const FString& Name);
	/** The first free character slot from 1, or INDEX_NONE when all are used. */
	static int32 FirstFreeSlot(const TArray<int32>& UsedSlots, int32 MaxSlots);

protected:
	virtual UWidget* Build(const FBharatUI& UI) override;
	virtual void Poll() override;
	virtual EBharatUIColour GetBackground() const override { return EBharatUIColour::DeepViolet; }

private:
	UWidget* BuildOptions(const FBharatUI& UI);
	UWidget* BuildPicker(const FBharatUI& UI, const TCHAR* Kind, const FText& Label, FName Current, TFunction<void(FName)> OnPick) const;
	void Change(TFunctionRef<void(FBharatAppearance&)> Edit);
	void Create();
	void RefreshName();
	bool IsNameReady() const;

	UFUNCTION() void HandleNameChecked(bool bAvailable, const FString& Reason);
	UFUNCTION() void HandleCreated(bool bSuccess, const FString& CharacterId, const FString& Reason);

	UPROPERTY() TObjectPtr<UBharatCharacterCreator> Creator;
	UPROPERTY() TObjectPtr<UBharatCharacterPreview> Preview;
	UPROPERTY() FBharatAppearance Look;
	EBharatCreatorTab Tab = EBharatCreatorTab::Skin;
	FString NameText;
	FString CheckedName;
	double NameEditedAt = 0.0;
	bool bNameFree = false;
	FText NameNote;
	UPROPERTY() TObjectPtr<UTextBlock> NameNoteText;
	UPROPERTY() TObjectPtr<UBharatButton> ArriveButton;
	bool bCreating = false;
};
