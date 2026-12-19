// Copyright Dabdaba project. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"

#include "DabdabaCharacterSettings.generated.h"

/** Movement and stamina numbers (Project Settings > Game > Dabdaba Character). Both sides must use the same values. */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Dabdaba Character"))
class DABDABA_API UDabdabaCharacterSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Speed", meta = (ClampMin = "0", Units = "cm/s"))
	float WalkSpeed = 150.f;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Speed", meta = (ClampMin = "0", Units = "cm/s"))
	float JogSpeed = 340.f;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Speed", meta = (ClampMin = "0", Units = "cm/s"))
	float SprintSpeed = 600.f;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Speed", meta = (ClampMin = "0", Units = "cm/s"))
	float SwimSpeed = 160.f;

	/** Weighty acceleration: about half a second from rest to a jog. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Speed", meta = (ClampMin = "0"))
	float Acceleration = 800.f;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Speed", meta = (ClampMin = "0"))
	float BrakingDeceleration = 1100.f;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Stamina", meta = (ClampMin = "1"))
	float MaxStamina = 100.f;

	/** Stamina used per second of sprinting; 100 / 8 gives 12.5 seconds of sprint. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Stamina", meta = (ClampMin = "0"))
	float SprintDrainPerSecond = 8.f;

	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Stamina", meta = (ClampMin = "0"))
	float RegenPerSecond = 10.f;

	/** Stamina lost by one jump. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Stamina", meta = (ClampMin = "0"))
	float JumpCost = 8.f;

	/** After running dry, stamina must climb back to this before sprinting works again. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Stamina", meta = (ClampMin = "0"))
	float ExhaustedRecovery = 20.f;

	/** Claimed speed may exceed the allowed speed by this factor (jitter, slopes) before it counts as a violation. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Anti-cheat", meta = (ClampMin = "1"))
	float SpeedTolerance = 1.35f;

	/** A claimed position further than this from the server's own simulation is a violation. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Anti-cheat", meta = (ClampMin = "0", Units = "cm"))
	float TeleportDistance = 500.f;

	/** Violations fade at this many per second, so a lag spike alone never adds up to a kick. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Anti-cheat", meta = (ClampMin = "0"))
	float ViolationDecayPerSecond = 0.5f;

	/** Score at which the game mode is told; it logs and removes the player. */
	UPROPERTY(Config, EditAnywhere, BlueprintReadOnly, Category = "Anti-cheat", meta = (ClampMin = "1"))
	float ViolationLimit = 20.f;
};
