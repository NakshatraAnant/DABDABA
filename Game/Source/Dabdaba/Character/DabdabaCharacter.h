// Copyright Dabdaba project. All rights reserved.

#pragma once

#include "AbilitySystemInterface.h"
#include "Character/DabdabaCharacterTypes.h"
#include "Core/DabdabaTypes.h"
#include "CoreMinimal.h"
#include "GameFramework/Character.h"

#include "DabdabaCharacter.generated.h"

class ADabdabaPlayerState;
class UDabdabaAbilitySystemComponent;
class UDabdabaAppearanceComponent;
class UDabdabaCharacterMovementComponent;
class UDabdabaHealthAttributeSet;
class UDabdabaInjuryComponent;
class UDabdabaNeedsComponent;
class UCameraComponent;
class UInputAction;
class UInputMappingContext;
class USpringArmComponent;
struct FInputActionValue;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDabdabaCharacterEvent, ADabdabaCharacter*, Character);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FDabdabaVehicleChangedEvent, ADabdabaCharacter*, Character, AActor*, Vehicle);

/**
 * The player's body. A modular receiver: other systems attach their own components with DABDABA_INJECT_COMPONENT
 * (docs/dev/CONTRACTS.md, section 6). The public surface is the one fixed in CONTRACTS section 9.
 */
UCLASS()
class DABDABA_API ADabdabaCharacter : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	explicit ADabdabaCharacter(const FObjectInitializer& ObjectInitializer);

	virtual void PreInitializeComponents() override;
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void UnPossessed() override;
	virtual void OnJumped_Implementation() override;
	virtual void TeleportSucceeded(bool bIsATest) override;
	virtual void PawnClientRestart() override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Character")
	UDabdabaAbilitySystemComponent* GetDabdabaAbilitySystem() const { return AbilitySystem; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Character")
	UDabdabaInjuryComponent* GetInjuries() const { return Injuries; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Character")
	UDabdabaNeedsComponent* GetNeeds() const { return Needs; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Character")
	UDabdabaAppearanceComponent* GetAppearance() const { return Appearance; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Character")
	UDabdabaCharacterMovementComponent* GetDabdabaMovement() const;

	/** The player who owns this body, also while they are driving (the controller then possesses the vehicle). */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Character")
	ADabdabaPlayerState* GetDabdabaPlayerState() const;

	/** Server and owner: the controller of the player who owns this body, also while they are driving. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Character")
	AController* GetOwningController() const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Character")
	bool IsDowned() const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Character")
	AActor* GetCurrentVehicle() const { return CurrentVehicle; }

	/** Server: called by the vehicle when this character gets in (driver or passenger) or out (null). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Dabdaba|Character")
	void SetCurrentVehicle(AActor* Vehicle);

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Character")
	bool IsWearingHelmet() const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Character")
	bool IsWearingSeatbelt() const { return bSeatbelt && CurrentVehicle != nullptr; }

	/** Server: one validated hit. */
	void ApplyBodyDamage(const FDabdabaDamageEvent& Event);

	/** Fastens or opens the seatbelt; only possible inside a vehicle. */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Dabdaba|Character")
	void ServerSetSeatbelt(bool bFastened);

	/** Health 0..MaxHealth, for the HUD and for medics. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Character")
	float GetHealth() const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Character")
	float GetMaxHealth() const;

	/** Touch controls call these directly; keyboard and gamepad go through the input actions below. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Input")
	void MoveByStick(FVector2D Axis);

	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Input")
	void LookByDrag(FVector2D Delta);

	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Input")
	void RequestGait(EDabdabaGait Gait);

	/** Fired by the injury component on the server and on every client. */
	void HandleDownedChanged(bool bIsDowned);

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Character")
	FDabdabaCharacterEvent OnDowned;

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Character")
	FDabdabaCharacterEvent OnRevived;

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Character")
	FDabdabaVehicleChangedEvent OnVehicleChanged;

protected:
	UFUNCTION()
	void OnRep_CurrentVehicle();

	/** Input assets are set on the Blueprint child (docs/manual/WS-D.md). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputMappingContext> InputMapping;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> MoveAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> LookAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> JumpAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> SprintAction;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> WalkAction;

private:
	void ApplyVehicleState();
	void HandleMoveInput(const FInputActionValue& Value);
	void HandleLookInput(const FInputActionValue& Value);
	void HandleSprintStarted();
	void HandleWalkStarted();
	void HandleGaitEnded();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UDabdabaAbilitySystemComponent> AbilitySystem;

	UPROPERTY()
	TObjectPtr<UDabdabaHealthAttributeSet> HealthAttributes;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UDabdabaInjuryComponent> Injuries;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UDabdabaNeedsComponent> Needs;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UDabdabaAppearanceComponent> Appearance;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USpringArmComponent> CameraBoom;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UCameraComponent> FollowCamera;

	/** APawn clears its own PlayerState while the controller drives; this one stays. */
	UPROPERTY(Replicated)
	TObjectPtr<ADabdabaPlayerState> OwningPlayerState;

	UPROPERTY(ReplicatedUsing = OnRep_CurrentVehicle)
	TObjectPtr<AActor> CurrentVehicle;

	UPROPERTY(Replicated)
	bool bSeatbelt = false;

	/** Vehicle state last applied to the capsule and movement mode on this machine. */
	bool bVehicleStateApplied = false;
};
