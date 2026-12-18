// Copyright Bharat project. All rights reserved.

#pragma once

#include "AbilitySystemInterface.h"
#include "Character/BharatCharacterTypes.h"
#include "Core/BharatTypes.h"
#include "CoreMinimal.h"
#include "GameFramework/Character.h"

#include "BharatCharacter.generated.h"

class ABharatPlayerState;
class UBharatAbilitySystemComponent;
class UBharatAppearanceComponent;
class UBharatCharacterMovementComponent;
class UBharatHealthAttributeSet;
class UBharatInjuryComponent;
class UBharatNeedsComponent;
class UCameraComponent;
class UInputAction;
class UInputMappingContext;
class USpringArmComponent;
struct FInputActionValue;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBharatCharacterEvent, ABharatCharacter*, Character);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBharatVehicleChangedEvent, ABharatCharacter*, Character, AActor*, Vehicle);

/**
 * The player's body. A modular receiver: other systems attach their own components with BHARAT_INJECT_COMPONENT
 * (docs/dev/CONTRACTS.md, section 6). The public surface is the one fixed in CONTRACTS section 9.
 */
UCLASS()
class BHARAT_API ABharatCharacter : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	explicit ABharatCharacter(const FObjectInitializer& ObjectInitializer);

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

	UFUNCTION(BlueprintPure, Category = "Bharat|Character")
	UBharatAbilitySystemComponent* GetBharatAbilitySystem() const { return AbilitySystem; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Character")
	UBharatInjuryComponent* GetInjuries() const { return Injuries; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Character")
	UBharatNeedsComponent* GetNeeds() const { return Needs; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Character")
	UBharatAppearanceComponent* GetAppearance() const { return Appearance; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Character")
	UBharatCharacterMovementComponent* GetBharatMovement() const;

	/** The player who owns this body, also while they are driving (the controller then possesses the vehicle). */
	UFUNCTION(BlueprintPure, Category = "Bharat|Character")
	ABharatPlayerState* GetBharatPlayerState() const;

	/** Server and owner: the controller of the player who owns this body, also while they are driving. */
	UFUNCTION(BlueprintPure, Category = "Bharat|Character")
	AController* GetOwningController() const;

	UFUNCTION(BlueprintPure, Category = "Bharat|Character")
	bool IsDowned() const;

	UFUNCTION(BlueprintPure, Category = "Bharat|Character")
	AActor* GetCurrentVehicle() const { return CurrentVehicle; }

	/** Server: called by the vehicle when this character gets in (driver or passenger) or out (null). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Bharat|Character")
	void SetCurrentVehicle(AActor* Vehicle);

	UFUNCTION(BlueprintPure, Category = "Bharat|Character")
	bool IsWearingHelmet() const;

	UFUNCTION(BlueprintPure, Category = "Bharat|Character")
	bool IsWearingSeatbelt() const { return bSeatbelt && CurrentVehicle != nullptr; }

	/** Server: one validated hit. */
	void ApplyBodyDamage(const FBharatDamageEvent& Event);

	/** Fastens or opens the seatbelt; only possible inside a vehicle. */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Bharat|Character")
	void ServerSetSeatbelt(bool bFastened);

	/** Health 0..MaxHealth, for the HUD and for medics. */
	UFUNCTION(BlueprintPure, Category = "Bharat|Character")
	float GetHealth() const;

	UFUNCTION(BlueprintPure, Category = "Bharat|Character")
	float GetMaxHealth() const;

	/** Touch controls call these directly; keyboard and gamepad go through the input actions below. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Input")
	void MoveByStick(FVector2D Axis);

	UFUNCTION(BlueprintCallable, Category = "Bharat|Input")
	void LookByDrag(FVector2D Delta);

	UFUNCTION(BlueprintCallable, Category = "Bharat|Input")
	void RequestGait(EBharatGait Gait);

	/** Fired by the injury component on the server and on every client. */
	void HandleDownedChanged(bool bIsDowned);

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Character")
	FBharatCharacterEvent OnDowned;

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Character")
	FBharatCharacterEvent OnRevived;

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Character")
	FBharatVehicleChangedEvent OnVehicleChanged;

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
	TObjectPtr<UBharatAbilitySystemComponent> AbilitySystem;

	UPROPERTY()
	TObjectPtr<UBharatHealthAttributeSet> HealthAttributes;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UBharatInjuryComponent> Injuries;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UBharatNeedsComponent> Needs;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UBharatAppearanceComponent> Appearance;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USpringArmComponent> CameraBoom;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UCameraComponent> FollowCamera;

	/** APawn clears its own PlayerState while the controller drives; this one stays. */
	UPROPERTY(Replicated)
	TObjectPtr<ABharatPlayerState> OwningPlayerState;

	UPROPERTY(ReplicatedUsing = OnRep_CurrentVehicle)
	TObjectPtr<AActor> CurrentVehicle;

	UPROPERTY(Replicated)
	bool bSeatbelt = false;

	/** Vehicle state last applied to the capsule and movement mode on this machine. */
	bool bVehicleStateApplied = false;
};
