// Interface, accessibility and control choices, kept on the device (docs/04_Realism_and_controls.md, "Accessibility").

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "UI/DabdabaUIStyle.h"
#include "DabdabaClientSettings.generated.h"

class APlayerController;

USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaClientPrefs
{
	GENERATED_BODY()

	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Dabdaba") FString Language = TEXT("en");
	/** 0 = 100%, 1 = 125%, 2 = 150%. */
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Dabdaba") int32 TextScaleStep = 0;
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Dabdaba") EDabdabaColourBlindMode ColourBlind = EDabdabaColourBlindMode::Off;
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Dabdaba") bool bSubtitles = true;
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Dabdaba") bool bSpeakerNames = true;
	/** Shows an arrow and a word for horns, sirens and shots near the player. */
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Dabdaba") bool bVisualSoundCues = false;
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Dabdaba") bool bQuickPhrases = true;
	/** Hides the HUD until something needs attention. */
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Dabdaba") bool bImmersive = false;
	/** Automatic throttle; the thumb only steers, and a tap on the other side brakes. */
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Dabdaba") bool bOneThumbDriving = false;
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Dabdaba") bool bHaptics = true;
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Dabdaba") float ScreenShake = 1.f;
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Dabdaba") float ControlScale = 1.f;
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Dabdaba") bool bLeftHanded = false;
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Dabdaba") bool bMaskProfanity = true;
	/** Offset of each moved HUD control from its default place, in design units. */
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Dabdaba") TMap<FName, FVector2D> ControlOffsets;
	/** Which HUD slot each action sits in, when the player has swapped buttons. */
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Dabdaba") TMap<FName, FName> ControlSwaps;
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Dabdaba") bool bRoleplayCodeAccepted = false;
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Dabdaba") FString LastServerId;
};

UCLASS()
class DABDABA_API UDabdabaClientSettingsSave : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY(SaveGame) FDabdabaClientPrefs Prefs;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FDabdabaClientPrefsChanged);

UCLASS()
class DABDABA_API UDabdabaClientSettings : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UDabdabaClientSettings* Get(const UObject* WorldContext);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|UI")
	const FDabdabaClientPrefs& GetPrefs() const { return Prefs; }

	/** Clamps, saves and applies the new values. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|UI")
	void SetPrefs(const FDabdabaClientPrefs& NewPrefs);

	static FDabdabaClientPrefs Sanitize(const FDabdabaClientPrefs& In);

	/** A short buzz, when haptics are on. Strength 0 to 1. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|UI")
	void Buzz(APlayerController* Controller, float Strength, float Seconds = 0.05f) const;

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|UI")
	FDabdabaClientPrefsChanged OnPrefsChanged;

private:
	void Apply() const;

	UPROPERTY() FDabdabaClientPrefs Prefs;
};
