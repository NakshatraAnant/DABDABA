// Copyright Bharat project. All rights reserved.

#include "Character/BharatCharacter.h"

#include "Camera/CameraComponent.h"
#include "Character/BharatAbilitySystemComponent.h"
#include "Character/BharatAppearance.h"
#include "Character/BharatCharacterMovementComponent.h"
#include "Character/BharatHealthAttributeSet.h"
#include "Character/BharatInjuryComponent.h"
#include "Character/BharatNeedsComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/GameFrameworkComponentManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputActionValue.h"
#include "Net/BharatPlayerController.h"
#include "Net/BharatPlayerState.h"
#include "Net/BharatRelevancySubsystem.h"
#include "Net/UnrealNetwork.h"

ABharatCharacter::ABharatCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UBharatCharacterMovementComponent>(ACharacter::CharacterMovementComponentName))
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

	AbilitySystem = CreateDefaultSubobject<UBharatAbilitySystemComponent>(TEXT("AbilitySystem"));
	HealthAttributes = CreateDefaultSubobject<UBharatHealthAttributeSet>(TEXT("HealthAttributes"));
	Injuries = CreateDefaultSubobject<UBharatInjuryComponent>(TEXT("Injuries"));
	Needs = CreateDefaultSubobject<UBharatNeedsComponent>(TEXT("Needs"));
	Appearance = CreateDefaultSubobject<UBharatAppearanceComponent>(TEXT("Appearance"));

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

void ABharatCharacter::PreInitializeComponents()
{
	Super::PreInitializeComponents();
	UGameFrameworkComponentManager::AddGameFrameworkComponentReceiver(this);
	UBharatRelevancySubsystem::ApplyRelevancy(this);
}

void ABharatCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	AbilitySystem->InitAbilityActorInfo(this, this);
}

void ABharatCharacter::BeginPlay()
{
	UGameFrameworkComponentManager::SendGameFrameworkComponentExtensionEvent(this, UGameFrameworkComponentManager::NAME_GameActorReady);
	Super::BeginPlay();
}

void ABharatCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UGameFrameworkComponentManager::RemoveGameFrameworkComponentReceiver(this);
	Super::EndPlay(EndPlayReason);
}

void ABharatCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABharatCharacter, OwningPlayerState);
	DOREPLIFETIME(ABharatCharacter, CurrentVehicle);
	DOREPLIFETIME(ABharatCharacter, bSeatbelt);
}

UAbilitySystemComponent* ABharatCharacter::GetAbilitySystemComponent() const
{
	return AbilitySystem;
}

UBharatCharacterMovementComponent* ABharatCharacter::GetBharatMovement() const
{
	return Cast<UBharatCharacterMovementComponent>(GetCharacterMovement());
}

void ABharatCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	if (ABharatPlayerState* NewState = GetPlayerState<ABharatPlayerState>())
	{
		OwningPlayerState = NewState;
	}
	if (ABharatPlayerController* PlayerController = Cast<ABharatPlayerController>(NewController))
	{
		PlayerController->SetBharatCharacter(this);
	}
	AbilitySystem->RefreshAbilityActorInfo();
	GetBharatMovement()->ResetMoveValidation();
}

void ABharatCharacter::UnPossessed()
{
	Super::UnPossessed();
	// While the controller drives, this body must still accept its owner's RPCs (seatbelt, first aid, eating).
	if (CurrentVehicle)
	{
		SetOwner(GetOwningController());
	}
}

void ABharatCharacter::OnJumped_Implementation()
{
	Super::OnJumped_Implementation();
	GetBharatMovement()->HandleJumped();
}

void ABharatCharacter::TeleportSucceeded(bool bIsATest)
{
	Super::TeleportSucceeded(bIsATest);
	if (!bIsATest && HasAuthority())
	{
		GetBharatMovement()->ResetMoveValidation();
	}
}

ABharatPlayerState* ABharatCharacter::GetBharatPlayerState() const
{
	return OwningPlayerState ? OwningPlayerState.Get() : GetPlayerState<ABharatPlayerState>();
}

AController* ABharatCharacter::GetOwningController() const
{
	if (Controller)
	{
		return Controller;
	}
	return OwningPlayerState ? OwningPlayerState->GetOwningController() : nullptr;
}

bool ABharatCharacter::IsDowned() const
{
	return Injuries && Injuries->IsDowned();
}

bool ABharatCharacter::IsWearingHelmet() const
{
	return Appearance && Appearance->IsWearingHelmet();
}

void ABharatCharacter::ApplyBodyDamage(const FBharatDamageEvent& Event)
{
	if (HasAuthority() && CanBeDamaged())
	{
		Injuries->ApplyBodyDamage(Event);
	}
}

float ABharatCharacter::GetHealth() const
{
	return HealthAttributes ? HealthAttributes->GetHealth() : 0.f;
}

float ABharatCharacter::GetMaxHealth() const
{
	return HealthAttributes ? HealthAttributes->GetMaxHealth() : 0.f;
}

// --- Vehicles ---

void ABharatCharacter::SetCurrentVehicle(AActor* Vehicle)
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
	GetBharatMovement()->ResetMoveValidation();
	ApplyVehicleState();
	OnVehicleChanged.Broadcast(this, CurrentVehicle);
}

void ABharatCharacter::OnRep_CurrentVehicle()
{
	ApplyVehicleState();
	OnVehicleChanged.Broadcast(this, CurrentVehicle);
}

void ABharatCharacter::ApplyVehicleState()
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

void ABharatCharacter::ServerSetSeatbelt_Implementation(bool bFastened)
{
	bSeatbelt = bFastened && CurrentVehicle != nullptr && !IsDowned();
}

void ABharatCharacter::HandleDownedChanged(bool bIsDowned)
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

void ABharatCharacter::PawnClientRestart()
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

void ABharatCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!Input)
	{
		return;
	}
	if (MoveAction)
	{
		Input->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ABharatCharacter::HandleMoveInput);
	}
	if (LookAction)
	{
		Input->BindAction(LookAction, ETriggerEvent::Triggered, this, &ABharatCharacter::HandleLookInput);
	}
	if (JumpAction)
	{
		Input->BindAction(JumpAction, ETriggerEvent::Started, this, &ACharacter::Jump);
		Input->BindAction(JumpAction, ETriggerEvent::Completed, this, &ACharacter::StopJumping);
	}
	if (SprintAction)
	{
		Input->BindAction(SprintAction, ETriggerEvent::Started, this, &ABharatCharacter::HandleSprintStarted);
		Input->BindAction(SprintAction, ETriggerEvent::Completed, this, &ABharatCharacter::HandleGaitEnded);
	}
	if (WalkAction)
	{
		Input->BindAction(WalkAction, ETriggerEvent::Started, this, &ABharatCharacter::HandleWalkStarted);
		Input->BindAction(WalkAction, ETriggerEvent::Completed, this, &ABharatCharacter::HandleGaitEnded);
	}
}

void ABharatCharacter::HandleMoveInput(const FInputActionValue& Value)
{
	MoveByStick(Value.Get<FVector2D>());
}

void ABharatCharacter::HandleLookInput(const FInputActionValue& Value)
{
	LookByDrag(Value.Get<FVector2D>());
}

void ABharatCharacter::HandleSprintStarted()
{
	RequestGait(EBharatGait::Sprint);
}

void ABharatCharacter::HandleWalkStarted()
{
	RequestGait(EBharatGait::Walk);
}

void ABharatCharacter::HandleGaitEnded()
{
	RequestGait(EBharatGait::Jog);
}

void ABharatCharacter::MoveByStick(FVector2D Axis)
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

void ABharatCharacter::LookByDrag(FVector2D Delta)
{
	AddControllerYawInput(static_cast<float>(Delta.X));
	AddControllerPitchInput(static_cast<float>(Delta.Y));
}

void ABharatCharacter::RequestGait(EBharatGait Gait)
{
	GetBharatMovement()->SetRequestedGait(Gait);
}
