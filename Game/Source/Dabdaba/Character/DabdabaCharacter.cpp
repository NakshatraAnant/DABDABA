// Copyright Dabdaba project. All rights reserved.

#include "Character/DabdabaCharacter.h"

#include "Camera/CameraComponent.h"
#include "Character/DabdabaAbilitySystemComponent.h"
#include "Character/DabdabaAppearance.h"
#include "Character/DabdabaCharacterMovementComponent.h"
#include "Character/DabdabaHealthAttributeSet.h"
#include "Character/DabdabaInjuryComponent.h"
#include "Character/DabdabaNeedsComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/GameFrameworkComponentManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputActionValue.h"
#include "Look/DabdabaLookSubsystem.h"
#include "Net/DabdabaPlayerController.h"
#include "Net/DabdabaPlayerState.h"
#include "Net/DabdabaRelevancySubsystem.h"
#include "Net/UnrealNetwork.h"

ADabdabaCharacter::ADabdabaCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UDabdabaCharacterMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	SetReplicatingMovement(true);

	GetCapsuleComponent()->InitCapsuleSize(34.f, 88.f);
	GetMesh()->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -88.f), FRotator(0.f, -90.f, 0.f));
	// No pose updates for bodies nobody sees; hit checks use the capsule history (Combat), not the bones.
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickMontagesWhenNotRendered;

	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	AbilitySystem = CreateDefaultSubobject<UDabdabaAbilitySystemComponent>(TEXT("AbilitySystem"));
	HealthAttributes = CreateDefaultSubobject<UDabdabaHealthAttributeSet>(TEXT("HealthAttributes"));
	Injuries = CreateDefaultSubobject<UDabdabaInjuryComponent>(TEXT("Injuries"));
	Needs = CreateDefaultSubobject<UDabdabaNeedsComponent>(TEXT("Needs"));
	Appearance = CreateDefaultSubobject<UDabdabaAppearanceComponent>(TEXT("Appearance"));

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->TargetArmLength = 320.f;
	CameraBoom->SocketOffset = FVector(0.f, 45.f, 60.f);
	CameraBoom->bUsePawnControlRotation = true;
	CameraBoom->bEnableCameraLag = true;
	CameraBoom->CameraLagSpeed = 14.f;
	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;
}

void ADabdabaCharacter::PreInitializeComponents()
{
	Super::PreInitializeComponents();
	UGameFrameworkComponentManager::AddGameFrameworkComponentReceiver(this);
	UDabdabaRelevancySubsystem::ApplyRelevancy(this);
}

void ADabdabaCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	AbilitySystem->InitAbilityActorInfo(this, this);
}

void ADabdabaCharacter::BeginPlay()
{
	UGameFrameworkComponentManager::SendGameFrameworkComponentExtensionEvent(this, UGameFrameworkComponentManager::NAME_GameActorReady);
	Super::BeginPlay();
	UDabdabaLookSubsystem::SetUpCamera(FollowCamera, false);
}

void ADabdabaCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UGameFrameworkComponentManager::RemoveGameFrameworkComponentReceiver(this);
	Super::EndPlay(EndPlayReason);
}

void ADabdabaCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADabdabaCharacter, OwningPlayerState);
	DOREPLIFETIME(ADabdabaCharacter, CurrentVehicle);
	DOREPLIFETIME(ADabdabaCharacter, bSeatbelt);
}

UAbilitySystemComponent* ADabdabaCharacter::GetAbilitySystemComponent() const
{
	return AbilitySystem;
}

UDabdabaCharacterMovementComponent* ADabdabaCharacter::GetDabdabaMovement() const
{
	return Cast<UDabdabaCharacterMovementComponent>(GetCharacterMovement());
}

void ADabdabaCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	if (ADabdabaPlayerState* NewState = GetPlayerState<ADabdabaPlayerState>())
	{
		OwningPlayerState = NewState;
	}
	if (ADabdabaPlayerController* PlayerController = Cast<ADabdabaPlayerController>(NewController))
	{
		PlayerController->SetDabdabaCharacter(this);
	}
	AbilitySystem->RefreshAbilityActorInfo();
	GetDabdabaMovement()->ResetMoveValidation();
}

void ADabdabaCharacter::UnPossessed()
{
	Super::UnPossessed();
	// While the controller drives, this body must still accept its owner's RPCs (seatbelt, first aid, eating).
	if (CurrentVehicle)
	{
		SetOwner(GetOwningController());
	}
}

void ADabdabaCharacter::OnJumped_Implementation()
{
	Super::OnJumped_Implementation();
	GetDabdabaMovement()->HandleJumped();
}

void ADabdabaCharacter::TeleportSucceeded(bool bIsATest)
{
	Super::TeleportSucceeded(bIsATest);
	if (!bIsATest && HasAuthority())
	{
		GetDabdabaMovement()->ResetMoveValidation();
	}
}

ADabdabaPlayerState* ADabdabaCharacter::GetDabdabaPlayerState() const
{
	return OwningPlayerState ? OwningPlayerState.Get() : GetPlayerState<ADabdabaPlayerState>();
}

AController* ADabdabaCharacter::GetOwningController() const
{
	if (Controller)
	{
		return Controller;
	}
	return OwningPlayerState ? OwningPlayerState->GetOwningController() : nullptr;
}

bool ADabdabaCharacter::IsDowned() const
{
	return Injuries && Injuries->IsDowned();
}

bool ADabdabaCharacter::IsWearingHelmet() const
{
	return Appearance && Appearance->IsWearingHelmet();
}

void ADabdabaCharacter::ApplyBodyDamage(const FDabdabaDamageEvent& Event)
{
	if (HasAuthority() && CanBeDamaged())
	{
		Injuries->ApplyBodyDamage(Event);
	}
}

float ADabdabaCharacter::GetHealth() const
{
	return HealthAttributes ? HealthAttributes->GetHealth() : 0.f;
}

float ADabdabaCharacter::GetMaxHealth() const
{
	return HealthAttributes ? HealthAttributes->GetMaxHealth() : 0.f;
}

// --- Vehicles ---

void ADabdabaCharacter::SetCurrentVehicle(AActor* Vehicle)
{
	if (!HasAuthority() || CurrentVehicle == Vehicle)
	{
		return;
	}
	CurrentVehicle = Vehicle;
	bSeatbelt = false;
	if (Vehicle)
	{
		Needs->StopSleeping();
		if (!Controller)
		{
			SetOwner(GetOwningController());
		}
	}
	GetDabdabaMovement()->ResetMoveValidation();
	ApplyVehicleState();
	OnVehicleChanged.Broadcast(this, CurrentVehicle);
}

void ADabdabaCharacter::OnRep_CurrentVehicle()
{
	ApplyVehicleState();
	OnVehicleChanged.Broadcast(this, CurrentVehicle);
}

void ADabdabaCharacter::ApplyVehicleState()
{
	const bool bInVehicle = CurrentVehicle != nullptr;
	if (bInVehicle == bVehicleStateApplied)
	{
		return;
	}
	bVehicleStateApplied = bInVehicle;
	// Seated: the vehicle attaches and poses the body; the capsule must not push the vehicle about.
	GetCapsuleComponent()->SetCollisionEnabled(bInVehicle ? ECollisionEnabled::QueryOnly : ECollisionEnabled::QueryAndPhysics);
	if (bInVehicle)
	{
		GetCharacterMovement()->StopMovementImmediately();
		GetCharacterMovement()->DisableMovement();
	}
	else
	{
		GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	}
}

void ADabdabaCharacter::ServerSetSeatbelt_Implementation(bool bFastened)
{
	bSeatbelt = bFastened && CurrentVehicle != nullptr && !IsDowned();
}

void ADabdabaCharacter::HandleDownedChanged(bool bIsDowned)
{
	if (bIsDowned)
	{
		GetCharacterMovement()->StopMovementImmediately();
		StopJumping();
		OnDowned.Broadcast(this);
	}
	else
	{
		OnRevived.Broadcast(this);
	}
}

// --- Input ---

void ADabdabaCharacter::PawnClientRestart()
{
	Super::PawnClientRestart();
	const APlayerController* PlayerController = Cast<APlayerController>(Controller);
	const ULocalPlayer* LocalPlayer = PlayerController ? PlayerController->GetLocalPlayer() : nullptr;
	if (UEnhancedInputLocalPlayerSubsystem* Input = LocalPlayer ? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr; Input && InputMapping)
	{
		Input->RemoveMappingContext(InputMapping);
		Input->AddMappingContext(InputMapping, 0);
	}
}

void ADabdabaCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!Input)
	{
		return;
	}
	if (MoveAction)
	{
		Input->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ADabdabaCharacter::HandleMoveInput);
	}
	if (LookAction)
	{
		Input->BindAction(LookAction, ETriggerEvent::Triggered, this, &ADabdabaCharacter::HandleLookInput);
	}
	if (JumpAction)
	{
		Input->BindAction(JumpAction, ETriggerEvent::Started, this, &ACharacter::Jump);
		Input->BindAction(JumpAction, ETriggerEvent::Completed, this, &ACharacter::StopJumping);
	}
	if (SprintAction)
	{
		Input->BindAction(SprintAction, ETriggerEvent::Started, this, &ADabdabaCharacter::HandleSprintStarted);
		Input->BindAction(SprintAction, ETriggerEvent::Completed, this, &ADabdabaCharacter::HandleGaitEnded);
	}
	if (WalkAction)
	{
		Input->BindAction(WalkAction, ETriggerEvent::Started, this, &ADabdabaCharacter::HandleWalkStarted);
		Input->BindAction(WalkAction, ETriggerEvent::Completed, this, &ADabdabaCharacter::HandleGaitEnded);
	}
}

void ADabdabaCharacter::HandleMoveInput(const FInputActionValue& Value)
{
	MoveByStick(Value.Get<FVector2D>());
}

void ADabdabaCharacter::HandleLookInput(const FInputActionValue& Value)
{
	LookByDrag(Value.Get<FVector2D>());
}

void ADabdabaCharacter::HandleSprintStarted()
{
	RequestGait(EDabdabaGait::Sprint);
}

void ADabdabaCharacter::HandleWalkStarted()
{
	RequestGait(EDabdabaGait::Walk);
}

void ADabdabaCharacter::HandleGaitEnded()
{
	RequestGait(EDabdabaGait::Jog);
}

void ADabdabaCharacter::MoveByStick(FVector2D Axis)
{
	if (!Controller || IsDowned() || Axis.IsNearlyZero())
	{
		return;
	}
	if (Needs->IsSleeping())
	{
		Needs->ServerWakeUp();
		return;
	}
	const FRotator Yaw(0.0, Controller->GetControlRotation().Yaw, 0.0);
	const FRotationMatrix Axes(Yaw);
	AddMovementInput(Axes.GetUnitAxis(EAxis::X), static_cast<float>(Axis.Y));
	AddMovementInput(Axes.GetUnitAxis(EAxis::Y), static_cast<float>(Axis.X));
}

void ADabdabaCharacter::LookByDrag(FVector2D Delta)
{
	AddControllerYawInput(static_cast<float>(Delta.X));
	AddControllerPitchInput(static_cast<float>(Delta.Y));
}

void ADabdabaCharacter::RequestGait(EDabdabaGait Gait)
{
	GetDabdabaMovement()->SetRequestedGait(Gait);
}
