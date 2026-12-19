// The character creator: body, face, skin, hair, clothes and name (design/mockups/Creator.dc.html).

#pragma once

#include "Character/DabdabaAppearance.h"
#include "CoreMinimal.h"
#include "UI/DabdabaScreen.h"
#include "DabdabaCreatorScreen.generated.h"

class ADabdabaCharacter;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;

/** A character on a small stage, filmed into a texture, so any screen can show it and turn it round. */
UCLASS()
class DABDABA_API UDabdabaCharacterPreview : public UObject
{
	GENERATED_BODY()

public:
	/** Spawns the character far below the map. Does nothing without a game world. */
	void Start(UWorld* World);
	void Stop();
	void Show(const FDabdabaAppearance& Appearance);
	void Turn(float Degrees);
	UTextureRenderTarget2D* GetPicture() const { return Picture; }

private:
	UPROPERTY() TObjectPtr<ADabdabaCharacter> Character;
	UPROPERTY() TObjectPtr<AActor> Stage;
	UPROPERTY() TObjectPtr<USceneCaptureComponent2D> Camera;
	UPROPERTY() TObjectPtr<UTextureRenderTarget2D> Picture;
};

UENUM()
enum class EDabdabaCreatorTab : uint8
{
	Body,
	Face,
	Skin,
	Hair,
	Clothes,
	/** The birthmark that runs in the family, and the voice. */
	Family
};

UCLASS()
class DABDABA_API UDabdabaCreatorScreen : public UDabdabaScreen
{
	GENERATED_BODY()

public:
	virtual void OnShown() override;
	virtual void OnClosed() override;

	/** Length and spacing only. The server also checks words and uniqueness. */
	static bool IsNameShapeOk(const FString& Name);
	/** A first name and a family name make one character name. The story calls the hero by the first. */
	static FString JoinName(const FString& First, const FString& Family);
	/** The first free character slot from 1, or INDEX_NONE when all are used. */
	static int32 FirstFreeSlot(const TArray<int32>& UsedSlots, int32 MaxSlots);

protected:
	virtual UWidget* Build(const FDabdabaUI& UI) override;
	virtual void Poll() override;
	virtual EDabdabaUIColour GetBackground() const override { return EDabdabaUIColour::DeepViolet; }

private:
	UWidget* BuildOptions(const FDabdabaUI& UI);
	UWidget* BuildPicker(const FDabdabaUI& UI, const TCHAR* Kind, const FText& Label, FName Current, TFunction<void(FName)> OnPick) const;
	void Change(TFunctionRef<void(FDabdabaAppearance&)> Edit);
	void Create();
	void RefreshName();
	bool IsNameReady() const;
	FString FullName() const { return JoinName(FirstName, FamilyName); }

	UFUNCTION() void HandleNameChecked(bool bAvailable, const FString& Reason);
	UFUNCTION() void HandleCreated(bool bSuccess, const FString& CharacterId, const FString& Reason);

	UPROPERTY() TObjectPtr<UDabdabaCharacterCreator> Creator;
	UPROPERTY() TObjectPtr<UDabdabaCharacterPreview> Preview;
	UPROPERTY() FDabdabaAppearance Look;
	EDabdabaCreatorTab Tab = EDabdabaCreatorTab::Skin;
	FString FirstName;
	FString FamilyName;
	FString CheckedName;
	double NameEditedAt = 0.0;
	bool bNameFree = false;
	FText NameNote;
	UPROPERTY() TObjectPtr<UTextBlock> NameNoteText;
	UPROPERTY() TObjectPtr<UDabdabaButton> ArriveButton;
	bool bCreating = false;
};
