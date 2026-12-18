// Copyright Bharat project. All rights reserved.

#pragma once

#include "Character/BharatCharacterTypes.h"
#include "Character/BharatMoveValidator.h"
#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"

#include "BharatCharacterMovementComponent.generated.h"

class ABharatCharacter;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBharatStaminaEvent, float, Stamina);

/**
 * Walk, jog and sprint with stamina, predicted on the client and decided on the server. Gait requests travel in the
 * compressed move flags; stamina is simulated identically on both sides inside the move. A broken leg limps and cannot
 * run, a downed character does not move, a tired one accelerates slower.
 */
UCLASS()
class BHARAT_API UBharatCharacterMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	UBharatCharacterMovementComponent(const FObjectInitializer& ObjectInitializer);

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
	UFUNCTION(BlueprintCallable, Category = "Bharat|Movement")
	void SetRequestedGait(EBharatGait Gait);

	/** The gait actually in use (after stamina, injuries and the downed state). */
	UFUNCTION(BlueprintPure, Category = "Bharat|Movement")
	EBharatGait GetCurrentGait() const;

	UFUNCTION(BlueprintPure, Category = "Bharat|Movement")
	float GetStamina() const { return Stamina; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Movement")
	float GetMaxStamina() const;

	UFUNCTION(BlueprintPure, Category = "Bharat|Movement")
	bool IsSprinting() const { return GetCurrentGait() == EBharatGait::Sprint && Velocity.SizeSquared2D() > FMath::Square(10.f); }

	/** True from running dry until stamina has recovered to ExhaustedRecovery. */
	UFUNCTION(BlueprintPure, Category = "Bharat|Movement")
	bool IsExhausted() const { return bExhausted; }

	/** Position corrections this client has received since it spawned (lag tests, Bharat.Net.Corrections). */
	UFUNCTION(BlueprintPure, Category = "Bharat|Movement")
	int32 GetCorrectionCount() const { return CorrectionCount; }

	/** Server: forget claimed positions after a legitimate jump in position. */
	void ResetMoveValidation() { Validator.Reset(); }
	const FBharatMoveValidator& GetMoveValidator() const { return Validator; }

	/** One step of the stamina simulation; pure, shared by both sides and tested directly. */
	static float StepStamina(float Current, float Max, bool bSprinting, float RegenMultiplier, float FitnessPercent, float DeltaSeconds, bool& bInOutExhausted);

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Movement")
	FBharatStaminaEvent OnStaminaChanged;

protected:
	virtual void ServerMove_PerformMovement(const FCharacterNetworkMoveData& MoveData) override;

private:
	friend class FBharatSavedMove;

	const ABharatCharacter* GetBharatCharacter() const;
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

	FBharatMoveValidator Validator;
	int32 CorrectionCount = 0;
	float LastBroadcastStamina = -1.f;
};
