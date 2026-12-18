// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Subsystems/LocalPlayerSubsystem.h"

#include "BharatCombatPreferences.generated.h"

/** Touch combat options the settings screen exposes (docs/01_Game_design.md "Controls"). Saved on the device only. */
USTRUCT(BlueprintType)
struct BHARAT_API FBharatCombatPrefs
{
	GENERATED_BODY()

	/** 0 = off, 1 = strongest. Only pulls the crosshair; the server never trusts it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat") float AimAssistStrength = 0.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat") bool bGyroAim = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat") float GyroSensitivity = 1.f;
	/** Fires when the crosshair rests on a target, for players who cannot use a second thumb. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat") bool bAutoFire = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat") bool bCoverSnap = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat") float LookSensitivity = 1.f;
};

UCLASS()
class BHARAT_API UBharatCombatPrefsSave : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY() FBharatCombatPrefs Prefs;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBharatCombatPrefsChanged, const FBharatCombatPrefs&, Prefs);

/** Reads and writes the local player's combat options; the UI binds to it. */
UCLASS()
class BHARAT_API UBharatCombatPreferences : public ULocalPlayerSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	UFUNCTION(BlueprintPure, Category = "Bharat|Combat")
	const FBharatCombatPrefs& GetPrefs() const { return Prefs; }

	/** Clamps, saves to the device and broadcasts. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Combat")
	void SetPrefs(const FBharatCombatPrefs& NewPrefs);

	/** Clamps every field into its allowed range. */
	static FBharatCombatPrefs Sanitize(const FBharatCombatPrefs& In);

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Combat")
	FBharatCombatPrefsChanged OnPrefsChanged;

	static const TCHAR* SlotName;

private:
	FBharatCombatPrefs Prefs;
};
