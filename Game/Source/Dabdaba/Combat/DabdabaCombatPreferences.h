// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Subsystems/LocalPlayerSubsystem.h"

#include "DabdabaCombatPreferences.generated.h"

/** Touch combat options the settings screen exposes (docs/01_Game_design.md "Controls"). Saved on the device only. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaCombatPrefs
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
class DABDABA_API UDabdabaCombatPrefsSave : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY() FDabdabaCombatPrefs Prefs;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDabdabaCombatPrefsChanged, const FDabdabaCombatPrefs&, Prefs);

/** Reads and writes the local player's combat options; the UI binds to it. */
UCLASS()
class DABDABA_API UDabdabaCombatPreferences : public ULocalPlayerSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Combat")
	const FDabdabaCombatPrefs& GetPrefs() const { return Prefs; }

	/** Clamps, saves to the device and broadcasts. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Combat")
	void SetPrefs(const FDabdabaCombatPrefs& NewPrefs);

	/** Clamps every field into its allowed range. */
	static FDabdabaCombatPrefs Sanitize(const FDabdabaCombatPrefs& In);

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Combat")
	FDabdabaCombatPrefsChanged OnPrefsChanged;

	static const TCHAR* SlotName;

private:
	FDabdabaCombatPrefs Prefs;
};
