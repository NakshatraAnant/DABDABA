// Copyright Dabdaba project. All rights reserved.

#pragma once

#include "Character/DabdabaCharacterTypes.h"
#include "Character/DabdabaMoveValidator.h"
#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"

#include "DabdabaCharacterMovementComponent.generated.h"

class ADabdabaCharacter;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDabdabaStaminaEvent, float, Stamina);

/**
 * Walk, jog and sprint with stamina, predicted on the client and decided on the server. Gait requests travel in the
 * compressed move flags; stamina is simulated identically on both sides inside the move. A broken leg limps and cannot
 * run, a downed character does not move, a tired one accelerates slower.
 */
UCLASS()
class DABDABA_API UDabdabaCharacterMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	UDabdabaCharacterMovementComponent(const FObjectInitializer& ObjectInitializer);

	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual float GetMaxSpeed() const override;
	virtual float GetMaxAcceleration() const override;
	virtual bool CanAttemptJump() const override;
	virtual void UpdateFromCompressedFlags(uint8 Flags) override;
	virtual void UpdateCharacterStateBeforeMovement(float DeltaSeconds) override;
	virtual FNetworkPredictionData_Client* GetPredictionData_Client() const override;
	virtual void ClientHandleMoveResponse(const FCharacterMoveResponseDataContainer& MoveResponse) override;

	/** Called by the character on every real (not replayed) jump: takes the stamina cost. */
	void HandleJumped();

	/** Local input: what gait the player asks for. The server decides what they get. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Movement")
	void SetRequestedGait(EDabdabaGait Gait);

	/** The gait actually in use (after stamina, injuries and the downed state). */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Movement")
	EDabdabaGait GetCurrentGait() const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Movement")
	float GetStamina() const { return Stamina; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Movement")
	float GetMaxStamina() const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Movement")
	bool IsSprinting() const { return GetCurrentGait() == EDabdabaGait::Sprint && Velocity.SizeSquared2D() > FMath::Square(10.f); }

	/** True from running dry until stamina has recovered to ExhaustedRecovery. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Movement")
	bool IsExhausted() const { return bExhausted; }

	/** Position corrections this client has received since it spawned (lag tests, Dabdaba.Net.Corrections). */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Movement")
	int32 GetCorrectionCount() const { return CorrectionCount; }

	/** Server: forget claimed positions after a legitimate jump in position. */
	void ResetMoveValidation() { Validator.Reset(); }
	const FDabdabaMoveValidator& GetMoveValidator() const { return Validator; }

	/** One step of the stamina simulation; pure, shared by both sides and tested directly. */
	static float StepStamina(float Current, float Max, bool bSprinting, float RegenMultiplier, float FitnessPercent, float DeltaSeconds, bool& bInOutExhausted);

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Movement")
	FDabdabaStaminaEvent OnStaminaChanged;

protected:
	virtual void ServerMove_PerformMovement(const FCharacterNetworkMoveData& MoveData) override;

private:
	friend class FDabdabaSavedMove;

	const ADabdabaCharacter* GetDabdabaCharacter() const;
	bool CanSprintNow() const;
	float GetFitnessPercent() const;
	void PublishStamina();

	/** Move-flag state, restored for every replayed move. */
	uint8 bWantsToSprint : 1;
	uint8 bWantsToWalk : 1;
	bool bExhausted = false;
	float Stamina = 100.f;

	/** The server's stamina, for the owner to resynchronise after a correction. */
	UPROPERTY(Replicated)
	float ServerStamina = 100.f;

	UPROPERTY(Replicated)
	bool bServerExhausted = false;

	FDabdabaMoveValidator Validator;
	int32 CorrectionCount = 0;
	float LastBroadcastStamina = -1.f;
};
