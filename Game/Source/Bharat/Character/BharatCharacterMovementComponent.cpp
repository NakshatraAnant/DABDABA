// Copyright Bharat project. All rights reserved.

#include "Character/BharatCharacterMovementComponent.h"

#include "Character/BharatCharacter.h"
#include "Character/BharatCharacterSettings.h"
#include "Character/BharatInjuryComponent.h"
#include "Character/BharatNeedsComponent.h"
#include "Character/BharatProgressionComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Net/BharatGameMode.h"
#include "Net/BharatPlayerState.h"
#include "Net/UnrealNetwork.h"

/** A client move with the requested gait and the stamina it started with, so replays give the same result. */
class FBharatSavedMove final : public FSavedMove_Character
{
public:
	using Super = FSavedMove_Character;

	virtual void Clear() override
	{
		Super::Clear();
		bSprint = false;
		bWalk = false;
		bStartExhausted = false;
		StartStamina = 0.f;
	}

	virtual uint8 GetCompressedFlags() const override
	{
		uint8 Flags = Super::GetCompressedFlags();
		Flags |= bSprint ? FLAG_Custom_0 : 0;
		Flags |= bWalk ? FLAG_Custom_1 : 0;
		return Flags;
	}

	virtual bool CanCombineWith(const FSavedMovePtr& NewMove, ACharacter* InCharacter, float MaxDelta) const override
	{
		const FBharatSavedMove* Other = static_cast<const FBharatSavedMove*>(NewMove.Get());
		return bSprint == Other->bSprint && bWalk == Other->bWalk && bStartExhausted == Other->bStartExhausted && Super::CanCombineWith(NewMove, InCharacter, MaxDelta);
	}

	virtual void CombineWith(const FSavedMove_Character* OldMove, ACharacter* InCharacter, APlayerController* PC, const FVector& OldStartLocation) override
	{
		Super::CombineWith(OldMove, InCharacter, PC, OldStartLocation);
		const FBharatSavedMove* Old = static_cast<const FBharatSavedMove*>(OldMove);
		StartStamina = Old->StartStamina;
		if (UBharatCharacterMovementComponent* Movement = Cast<UBharatCharacterMovementComponent>(InCharacter->GetCharacterMovement()))
		{
			// The combined move is simulated again from its start.
			Movement->Stamina = Old->StartStamina;
			Movement->bExhausted = Old->bStartExhausted;
		}
	}

	virtual void SetMoveFor(ACharacter* InCharacter, float InDeltaTime, FVector const& NewAccel, FNetworkPredictionData_Client_Character& ClientData) override
	{
		Super::SetMoveFor(InCharacter, InDeltaTime, NewAccel, ClientData);
		if (const UBharatCharacterMovementComponent* Movement = Cast<UBharatCharacterMovementComponent>(InCharacter->GetCharacterMovement()))
		{
			bSprint = Movement->bWantsToSprint;
			bWalk = Movement->bWantsToWalk;
			bStartExhausted = Movement->bExhausted;
			StartStamina = Movement->Stamina;
		}
	}

	virtual void PrepMoveFor(ACharacter* InCharacter) override
	{
		Super::PrepMoveFor(InCharacter);
		if (UBharatCharacterMovementComponent* Movement = Cast<UBharatCharacterMovementComponent>(InCharacter->GetCharacterMovement()))
		{
			Movement->Stamina = StartStamina;
			Movement->bExhausted = bStartExhausted;
		}
	}

	bool bSprint = false;
	bool bWalk = false;
	bool bStartExhausted = false;
	float StartStamina = 0.f;
};

namespace
{
	class FBharatPredictionData final : public FNetworkPredictionData_Client_Character
	{
	public:
		using Super = FNetworkPredictionData_Client_Character;

		explicit FBharatPredictionData(const UCharacterMovementComponent& Movement)
			: Super(Movement)
		{
		}

		virtual FSavedMovePtr AllocateNewMove() override
		{
			return FSavedMovePtr(new FBharatSavedMove());
		}
	};
}

UBharatCharacterMovementComponent::UBharatCharacterMovementComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetIsReplicatedByDefault(true);
	bWantsToSprint = false;
	bWantsToWalk = false;
	NavAgentProps.bCanCrouch = true;
	bOrientRotationToMovement = true;
	RotationRate = FRotator(0.f, 420.f, 0.f);
	JumpZVelocity = 420.f;
	AirControl = 0.15f;
	GroundFriction = 6.f;
}

void UBharatCharacterMovementComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(UBharatCharacterMovementComponent, ServerStamina, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UBharatCharacterMovementComponent, bServerExhausted, COND_OwnerOnly);
}

void UBharatCharacterMovementComponent::BeginPlay()
{
	Super::BeginPlay();
	const UBharatCharacterSettings* Settings = GetDefault<UBharatCharacterSettings>();
	MaxWalkSpeed = Settings->JogSpeed;
	MaxSwimSpeed = Settings->SwimSpeed;
	MaxAcceleration = Settings->Acceleration;
	BrakingDecelerationWalking = Settings->BrakingDeceleration;
	Stamina = GetMaxStamina();
	ServerStamina = Stamina;
}

const ABharatCharacter* UBharatCharacterMovementComponent::GetBharatCharacter() const
{
	return Cast<ABharatCharacter>(CharacterOwner);
}

float UBharatCharacterMovementComponent::GetFitnessPercent() const
{
	const ABharatCharacter* Character = GetBharatCharacter();
	const ABharatPlayerState* PlayerState = Character ? Character->GetBharatPlayerState() : nullptr;
	const UBharatProgressionComponent* Progression = PlayerState ? PlayerState->GetProgression() : nullptr;
	return Progression ? Progression->GetPerkPercent(EBharatSkill::Fitness) : 0.f;
}

float UBharatCharacterMovementComponent::GetMaxStamina() const
{
	const ABharatCharacter* Character = GetBharatCharacter();
	const UBharatNeedsComponent* Needs = Character ? Character->GetNeeds() : nullptr;
	return GetDefault<UBharatCharacterSettings>()->MaxStamina * (Needs ? Needs->GetEffects().StaminaMaxMultiplier : 1.f);
}

void UBharatCharacterMovementComponent::SetRequestedGait(EBharatGait Gait)
{
	bWantsToSprint = Gait == EBharatGait::Sprint;
	bWantsToWalk = Gait == EBharatGait::Walk;
}

bool UBharatCharacterMovementComponent::CanSprintNow() const
{
	if (!bWantsToSprint || bExhausted || Stamina <= 0.f || Acceleration.IsNearlyZero())
	{
		return false;
	}
	const ABharatCharacter* Character = GetBharatCharacter();
	return Character && !IsCrouching() && (!Character->GetInjuries() || !Character->GetInjuries()->BlocksSprint());
}

EBharatGait UBharatCharacterMovementComponent::GetCurrentGait() const
{
	const UBharatCharacterSettings* Settings = GetDefault<UBharatCharacterSettings>();
	if (CharacterOwner && CharacterOwner->GetLocalRole() == ROLE_SimulatedProxy)
	{
		// Other players' requests are not replicated; their speed tells what animation to play.
		const float Speed = static_cast<float>(Velocity.Size2D());
		return Speed > (Settings->JogSpeed + Settings->SprintSpeed) * 0.5f ? EBharatGait::Sprint : Speed > (Settings->WalkSpeed + Settings->JogSpeed) * 0.5f ? EBharatGait::Jog : EBharatGait::Walk;
	}
	return CanSprintNow() ? EBharatGait::Sprint : bWantsToWalk ? EBharatGait::Walk : EBharatGait::Jog;
}

float UBharatCharacterMovementComponent::GetMaxSpeed() const
{
	const ABharatCharacter* Character = GetBharatCharacter();
	if (Character && Character->IsDowned())
	{
		return 0.f;
	}
	const UBharatInjuryComponent* Injuries = Character ? Character->GetInjuries() : nullptr;
	const float InjuryMultiplier = Injuries ? Injuries->GetSpeedMultiplier() : 1.f;
	if (MovementMode != MOVE_Walking && MovementMode != MOVE_NavWalking && MovementMode != MOVE_Falling)
	{
		return Super::GetMaxSpeed() * InjuryMultiplier;
	}
	if (IsCrouching())
	{
		return MaxWalkSpeedCrouched * InjuryMultiplier;
	}
	const UBharatCharacterSettings* Settings = GetDefault<UBharatCharacterSettings>();
	switch (GetCurrentGait())
	{
	case EBharatGait::Walk:
		return Settings->WalkSpeed * InjuryMultiplier;
	case EBharatGait::Sprint:
		return Settings->SprintSpeed * InjuryMultiplier;
	case EBharatGait::Jog:
		break;
	}
	return Settings->JogSpeed * InjuryMultiplier;
}

float UBharatCharacterMovementComponent::GetMaxAcceleration() const
{
	const ABharatCharacter* Character = GetBharatCharacter();
	const UBharatNeedsComponent* Needs = Character ? Character->GetNeeds() : nullptr;
	// A tired or hungry body answers slower: half a second of reaction delay halves the acceleration.
	const float Delay = Needs ? Needs->GetEffects().ReactionDelaySeconds : 0.f;
	return Super::GetMaxAcceleration() * FMath::Clamp(1.f - Delay, 0.4f, 1.f);
}

bool UBharatCharacterMovementComponent::CanAttemptJump() const
{
	const ABharatCharacter* Character = GetBharatCharacter();
	const UBharatInjuryComponent* Injuries = Character ? Character->GetInjuries() : nullptr;
	if (Injuries && (Injuries->IsDowned() || Injuries->HasFracturedLeg()))
	{
		return false;
	}
	return Stamina >= GetDefault<UBharatCharacterSettings>()->JumpCost && Super::CanAttemptJump();
}

void UBharatCharacterMovementComponent::HandleJumped()
{
	Stamina = FMath::Max(0.f, Stamina - GetDefault<UBharatCharacterSettings>()->JumpCost);
	PublishStamina();
}

float UBharatCharacterMovementComponent::StepStamina(float Current, float Max, bool bSprinting, float RegenMultiplier, float FitnessPercent, float DeltaSeconds, bool& bInOutExhausted)
{
	const UBharatCharacterSettings* Settings = GetDefault<UBharatCharacterSettings>();
	const float Fitness = FMath::Clamp(FitnessPercent, 0.f, 100.f) / 100.f;
	const float Rate = bSprinting ? -Settings->SprintDrainPerSecond * (1.f - Fitness) : Settings->RegenPerSecond * FMath::Max(0.f, RegenMultiplier) * (1.f + Fitness);
	const float Next = FMath::Clamp(Current + Rate * DeltaSeconds, 0.f, FMath::Max(0.f, Max));
	if (Next <= 0.f)
	{
		bInOutExhausted = true;
	}
	else if (Next >= FMath::Min(Settings->ExhaustedRecovery, Max))
	{
		bInOutExhausted = false;
	}
	return Next;
}

void UBharatCharacterMovementComponent::UpdateCharacterStateBeforeMovement(float DeltaSeconds)
{
	Super::UpdateCharacterStateBeforeMovement(DeltaSeconds);
	if (!CharacterOwner || CharacterOwner->GetLocalRole() == ROLE_SimulatedProxy)
	{
		return;
	}
	const ABharatCharacter* Character = GetBharatCharacter();
	const UBharatNeedsComponent* Needs = Character ? Character->GetNeeds() : nullptr;
	Stamina = StepStamina(Stamina, GetMaxStamina(), CanSprintNow(), Needs ? Needs->GetEffects().StaminaRegenMultiplier : 1.f, GetFitnessPercent(), DeltaSeconds, bExhausted);
	PublishStamina();
}

void UBharatCharacterMovementComponent::PublishStamina()
{
	if (CharacterOwner && CharacterOwner->HasAuthority())
	{
		// Half-point steps: the owner only needs it to resynchronise.
		ServerStamina = FMath::RoundToFloat(Stamina * 2.f) * 0.5f;
		bServerExhausted = bExhausted;
	}
	if (FMath::Abs(Stamina - LastBroadcastStamina) >= 0.5f)
	{
		LastBroadcastStamina = Stamina;
		OnStaminaChanged.Broadcast(Stamina);
	}
}

void UBharatCharacterMovementComponent::UpdateFromCompressedFlags(uint8 Flags)
{
	Super::UpdateFromCompressedFlags(Flags);
	bWantsToSprint = (Flags & FSavedMove_Character::FLAG_Custom_0) != 0;
	bWantsToWalk = (Flags & FSavedMove_Character::FLAG_Custom_1) != 0;
}

FNetworkPredictionData_Client* UBharatCharacterMovementComponent::GetPredictionData_Client() const
{
	if (!ClientPredictionData)
	{
		UBharatCharacterMovementComponent* MutableThis = const_cast<UBharatCharacterMovementComponent*>(this);
		MutableThis->ClientPredictionData = new FBharatPredictionData(*this);
	}
	return ClientPredictionData;
}

void UBharatCharacterMovementComponent::ClientHandleMoveResponse(const FCharacterMoveResponseDataContainer& MoveResponse)
{
	if (MoveResponse.IsCorrection())
	{
		++CorrectionCount;
		// Shift every unacknowledged move to the server's stamina, so the replay cannot repeat the same mistake.
		const float Delta = ServerStamina - Stamina;
		Stamina = ServerStamina;
		bExhausted = bServerExhausted;
		if (FNetworkPredictionData_Client_Character* ClientData = GetPredictionData_Client_Character())
		{
			for (const FSavedMovePtr& Move : ClientData->SavedMoves)
			{
				FBharatSavedMove* Saved = static_cast<FBharatSavedMove*>(Move.Get());
				Saved->StartStamina = FMath::Max(0.f, Saved->StartStamina + Delta);
				Saved->bStartExhausted = bServerExhausted;
			}
		}
	}
	Super::ClientHandleMoveResponse(MoveResponse);
}

void UBharatCharacterMovementComponent::ServerMove_PerformMovement(const FCharacterNetworkMoveData& MoveData)
{
	Super::ServerMove_PerformMovement(MoveData);
	if (!CharacterOwner || !UpdatedComponent || MoveData.NetworkMoveType != FCharacterNetworkMoveData::ENetworkMoveType::NewMove)
	{
		return;
	}
	// On trains, lifts and boats the sent position is relative to the base; the engine's own check covers those.
	if (MovementBaseUtility::UseRelativeLocation(MoveData.MovementBase) || MovementMode == MOVE_None)
	{
		Validator.Reset();
		return;
	}
	const UBharatCharacterSettings* Settings = GetDefault<UBharatCharacterSettings>();
	FBharatMoveValidator::FLimits Limits;
	Limits.SpeedTolerance = Settings->SpeedTolerance;
	Limits.TeleportDistance = Settings->TeleportDistance;
	Limits.DecayPerSecond = Settings->ViolationDecayPerSecond;
	Limits.ScoreLimit = Settings->ViolationLimit;

	// Knockback and falls can carry a character faster than its legs.
	const float Allowed = FMath::Max(GetMaxSpeed(), static_cast<float>(Velocity.Size2D()));
	const FBharatMoveValidator::EVerdict Verdict = Validator.CheckMove(MoveData.Location, UpdatedComponent->GetComponentLocation(), MoveData.TimeStamp, Allowed, Limits);
	if (Verdict != FBharatMoveValidator::EVerdict::Ok && Validator.IsOverLimit(Limits))
	{
		AController* Controller = CharacterOwner->GetController();
		const float Score = Validator.GetScore();
		const int32 Violations = Validator.GetViolationCount();
		Validator = FBharatMoveValidator();
		if (ABharatGameMode* GameMode = GetWorld()->GetAuthGameMode<ABharatGameMode>())
		{
			GameMode->HandleMovementViolation(Controller, Score, Violations);
		}
	}
}
