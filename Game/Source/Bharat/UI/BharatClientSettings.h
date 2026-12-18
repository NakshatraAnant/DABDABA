// Interface, accessibility and control choices, kept on the device (docs/04_Realism_and_controls.md, "Accessibility").

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "UI/BharatUIStyle.h"
#include "BharatClientSettings.generated.h"

class APlayerController;

USTRUCT(BlueprintType)
struct BHARAT_API FBharatClientPrefs
{
	GENERATED_BODY()

	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Bharat") FString Language = TEXT("en");
	/** 0 = 100%, 1 = 125%, 2 = 150%. */
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Bharat") int32 TextScaleStep = 0;
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Bharat") EBharatColourBlindMode ColourBlind = EBharatColourBlindMode::Off;
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Bharat") bool bSubtitles = true;
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Bharat") bool bSpeakerNames = true;
	/** Shows an arrow and a word for horns, sirens and shots near the player. */
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Bharat") bool bVisualSoundCues = false;
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Bharat") bool bQuickPhrases = true;
	/** Hides the HUD until something needs attention. */
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Bharat") bool bImmersive = false;
	/** Automatic throttle; the thumb only steers, and a tap on the other side brakes. */
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Bharat") bool bOneThumbDriving = false;
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Bharat") bool bHaptics = true;
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Bharat") float ScreenShake = 1.f;
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Bharat") float ControlScale = 1.f;
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Bharat") bool bLeftHanded = false;
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Bharat") bool bMaskProfanity = true;
	/** Offset of each moved HUD control from its default place, in design units. */
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Bharat") TMap<FName, FVector2D> ControlOffsets;
	/** Which HUD slot each action sits in, when the player has swapped buttons. */
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Bharat") TMap<FName, FName> ControlSwaps;
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Bharat") bool bRoleplayCodeAccepted = false;
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadWrite, Category = "Bharat") FString LastServerId;
};

UCLASS()
class BHARAT_API UBharatClientSettingsSave : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY(SaveGame) FBharatClientPrefs Prefs;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FBharatClientPrefsChanged);

UCLASS()
class BHARAT_API UBharatClientSettings : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UBharatClientSettings* Get(const UObject* WorldContext);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	UFUNCTION(BlueprintPure, Category = "Bharat|UI")
	const FBharatClientPrefs& GetPrefs() const { return Prefs; }

	/** Clamps, saves and applies the new values. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|UI")
	void SetPrefs(const FBharatClientPrefs& NewPrefs);

	static FBharatClientPrefs Sanitize(const FBharatClientPrefs& In);

	/** A short buzz, when haptics are on. Strength 0 to 1. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|UI")
	void Buzz(APlayerController* Controller, float Strength, float Seconds = 0.05f) const;

	UPROPERTY(BlueprintAssignable, Category = "Bharat|UI")
	FBharatClientPrefsChanged OnPrefsChanged;

private:
	void Apply() const;

	UPROPERTY() FBharatClientPrefs Prefs;
};
