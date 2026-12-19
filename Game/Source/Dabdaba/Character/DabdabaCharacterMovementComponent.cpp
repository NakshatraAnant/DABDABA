// Copyright Dabdaba project. All rights reserved.

#include "Character/DabdabaCharacterMovementComponent.h"

#include "Character/DabdabaCharacter.h"
#include "Character/DabdabaCharacterSettings.h"
#include "Character/DabdabaInjuryComponent.h"
#include "Character/DabdabaNeedsComponent.h"
#include "Character/DabdabaProgressionComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Net/DabdabaGameMode.h"
#include "Net/DabdabaPlayerState.h"
#include "Net/UnrealNetwork.h"

/** A client move with the requested gait and the stamina it started with, so replays give the same result. */
class FDabdabaSavedMove final : public FSavedMove_Character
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
		const FDabdabaSavedMove* Other = static_cast<const FDabdabaSavedMove*>(NewMove.Get());
		return bSprint == Other->bSprint && bWalk == Other->bWalk && bStartExhausted == Other->bStartExhausted && Super::CanCombineWith(NewMove, InCharacter, MaxDelta);
	}

	virtual void CombineWith(const FSavedMove_Character* OldMove, ACharacter* InCharacter, APlayerController* PC, const FVector& OldStartLocation) override
	{
		Super::CombineWith(OldMove, InCharacter, PC, OldStartLocation);
		const FDabdabaSavedMove* Old = static_cast<const FDabdabaSavedMove*>(OldMove);
		StartStamina = Old->StartStamina;
		if (UDabdabaCharacterMovementComponent* Movement = Cast<UDabdabaCharacterMovementComponent>(InCharacter->GetCharacterMovement()))
		{
			// The combined move is simulated again from its start.
			Movement->Stamina = Old->StartStamina;
			Movement->bExhausted = Old->bStartExhausted;
		}
	}

	virtual void SetMoveFor(ACharacter* InCharacter, float InDeltaTime, FVector const& NewAccel, FNetworkPredictionData_Client_Character& ClientData) override
	{
		Super::SetMoveFor(InCharacter, InDeltaTime, NewAccel, ClientData);
		if (const UDabdabaCharacterMovementComponent* Movement = Cast<UDabdabaCharacterMovementComponent>(InCharacter->GetCharacterMovement()))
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
		if (UDabdabaCharacterMovementComponent* Movement = Cast<UDabdabaCharacterMovementComponent>(InCharacter->GetCharacterMovement()))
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
	class FDabdabaPredictionData final : public FNetworkPredictionData_Client_Character
	{
	public:
		using Super = FNetworkPredictionData_Client_Character;

		explicit FDabdabaPredictionData(const UCharacterMovementComponent& Movement)
			: Super(Movement)
		{
		}

		virtual FSavedMovePtr AllocateNewMove() override
		{
			return FSavedMovePtr(new FDabdabaSavedMove());
		}
	};
}

UDabdabaCharacterMovementComponent::UDabdabaCharacterMovementComponent(const FObjectInitializer& ObjectInitializer)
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

void UDabdabaCharacterMovementComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(UDabdabaCharacterMovementComponent, ServerStamina, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UDabdabaCharacterMovementComponent, bServerExhausted, COND_OwnerOnly);
}

void UDabdabaCharacterMovementComponent::BeginPlay()
{
	Super::BeginPlay();
	const UDabdabaCharacterSettings* Settings = GetDefault<UDabdabaCharacterSettings>();
	MaxWalkSpeed = Settings->JogSpeed;
	MaxSwimSpeed = Settings->SwimSpeed;
	MaxAcceleration = Settings->Acceleration;
	BrakingDecelerationWalking = Settings->BrakingDeceleration;
	Stamina = GetMaxStamina();
	ServerStamina = Stamina;
}

const ADabdabaCharacter* UDabdabaCharacterMovementComponent::GetDabdabaCharacter() const
{
	return Cast<ADabdabaCharacter>(CharacterOwner);
}

float UDabdabaCharacterMovementComponent::GetFitnessPercent() const
{
	const ADabdabaCharacter* Character = GetDabdabaCharacter();
	const ADabdabaPlayerState* PlayerState = Character ? Character->GetDabdabaPlayerState() : nullptr;
	const UDabdabaProgressionComponent* Progression = PlayerState ? PlayerState->GetProgression() : nullptr;
	return Progression ? Progression->GetPerkPercent(EDabdabaSkill::Fitness) : 0.f;
}

float UDabdabaCharacterMovementComponent::GetMaxStamina() const
{
	const ADabdabaCharacter* Character = GetDabdabaCharacter();
	const UDabdabaNeedsComponent* Needs = Character ? Character->GetNeeds() : nullptr;
	return GetDefault<UDabdabaCharacterSettings>()->MaxStamina * (Needs ? Needs->GetEffects().StaminaMaxMultiplier : 1.f);
}

void UDabdabaCharacterMovementComponent::SetRequestedGait(EDabdabaGait Gait)
{
	bWantsToSprint = Gait == EDabdabaGait::Sprint;
	bWantsToWalk = Gait == EDabdabaGait::Walk;
}

bool UDabdabaCharacterMovementComponent::CanSprintNow() const
{
	if (!bWantsToSprint || bExhausted || Stamina <= 0.f || Acceleration.IsNearlyZero())
	{
		return false;
	}
	const ADabdabaCharacter* Character = GetDabdabaCharacter();
	return Character && !IsCrouching() && (!Character->GetInjuries() || !Character->GetInjuries()->BlocksSprint());
}

EDabdabaGait UDabdabaCharacterMovementComponent::GetCurrentGait() const
{
	const UDabdabaCharacterSettings* Settings = GetDefault<UDabdabaCharacterSettings>();
	if (CharacterOwner && CharacterOwner->GetLocalRole() == ROLE_SimulatedProxy)
	{
		// Other players' requests are not replicated; their speed tells what animation to play.
		const float Speed = static_cast<float>(Velocity.Size2D());
		return Speed > (Settings->JogSpeed + Settings->SprintSpeed) * 0.5f ? EDabdabaGait::Sprint : Speed > (Settings->WalkSpeed + Settings->JogSpeed) * 0.5f ? EDabdabaGait::Jog : EDabdabaGait::Walk;
	}
	return CanSprintNow() ? EDabdabaGait::Sprint : bWantsToWalk ? EDabdabaGait::Walk : EDabdabaGait::Jog;
}

float UDabdabaCharacterMovementComponent::GetMaxSpeed() const
{
	const ADabdabaCharacter* Character = GetDabdabaCharacter();
	if (Character && Character->IsDowned())
	{
		return 0.f;
	}
	const UDabdabaInjuryComponent* Injuries = Character ? Character->GetInjuries() : nullptr;
	const float InjuryMultiplier = Injuries ? Injuries->GetSpeedMultiplier() : 1.f;
	if (MovementMode != MOVE_Walking && MovementMode != MOVE_NavWalking && MovementMode != MOVE_Falling)
	{
		return Super::GetMaxSpeed() * InjuryMultiplier;
	}
	if (IsCrouching())
	{
		return MaxWalkSpeedCrouched * InjuryMultiplier;
	}
	const UDabdabaCharacterSettings* Settings = GetDefault<UDabdabaCharacterSettings>();
	switch (GetCurrentGait())
	{
	case EDabdabaGait::Walk:
		return Settings->WalkSpeed * InjuryMultiplier;
	case EDabdabaGait::Sprint:
		return Settings->SprintSpeed * InjuryMultiplier;
	case EDabdabaGait::Jog:
		break;
	}
	return Settings->JogSpeed * InjuryMultiplier;
}

float UDabdabaCharacterMovementComponent::GetMaxAcceleration() const
{
	const ADabdabaCharacter* Character = GetDabdabaCharacter();
	const UDabdabaNeedsComponent* Needs = Character ? Character->GetNeeds() : nullptr;
	// A tired or hungry body answers slower: half a second of reaction delay halves the acceleration.
	const float Delay = Needs ? Needs->GetEffects().ReactionDelaySeconds : 0.f;
	return Super::GetMaxAcceleration() * FMath::Clamp(1.f - Delay, 0.4f, 1.f);
}

bool UDabdabaCharacterMovementComponent::CanAttemptJump() const
{
	const ADabdabaCharacter* Character = GetDabdabaCharacter();
	const UDabdabaInjuryComponent* Injuries = Character ? Character->GetInjuries() : nullptr;
	if (Injuries && (Injuries->IsDowned() || Injuries->HasFracturedLeg()))
	{
		return false;
	}
	return Stamina >= GetDefault<UDabdabaCharacterSettings>()->JumpCost && Super::CanAttemptJump();
}

void UDabdabaCharacterMovementComponent::HandleJumped()
{
	Stamina = FMath::Max(0.f, Stamina - GetDefault<UDabdabaCharacterSettings>()->JumpCost);
	PublishStamina();
}

float UDabdabaCharacterMovementComponent::StepStamina(float Current, float Max, bool bSprinting, float RegenMultiplier, float FitnessPercent, float DeltaSeconds, bool& bInOutExhausted)
{
	const UDabdabaCharacterSettings* Settings = GetDefault<UDabdabaCharacterSettings>();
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

void UDabdabaCharacterMovementComponent::UpdateCharacterStateBeforeMovement(float DeltaSeconds)
{
	Super::UpdateCharacterStateBeforeMovement(DeltaSeconds);
	if (!CharacterOwner || CharacterOwner->GetLocalRole() == ROLE_SimulatedProxy)
	{
		return;
	}
	const ADabdabaCharacter* Character = GetDabdabaCharacter();
	const UDabdabaNeedsComponent* Needs = Character ? Character->GetNeeds() : nullptr;
	Stamina = StepStamina(Stamina, GetMaxStamina(), CanSprintNow(), Needs ? Needs->GetEffects().StaminaRegenMultiplier : 1.f, GetFitnessPercent(), DeltaSeconds, bExhausted);
	PublishStamina();
}

void UDabdabaCharacterMovementComponent::PublishStamina()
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

void UDabdabaCharacterMovementComponent::UpdateFromCompressedFlags(uint8 Flags)
{
	Super::UpdateFromCompressedFlags(Flags);
	bWantsToSprint = (Flags & FSavedMove_Character::FLAG_Custom_0) != 0;
	bWantsToWalk = (Flags & FSavedMove_Character::FLAG_Custom_1) != 0;
}

FNetworkPredictionData_Client* UDabdabaCharacterMovementComponent::GetPredictionData_Client() const
{
	if (!ClientPredictionData)
	{
		UDabdabaCharacterMovementComponent* MutableThis = const_cast<UDabdabaCharacterMovementComponent*>(this);
		MutableThis->ClientPredictionData = new FDabdabaPredictionData(*this);
	}
	return ClientPredictionData;
}

void UDabdabaCharacterMovementComponent::ClientHandleMoveResponse(const FCharacterMoveResponseDataContainer& MoveResponse)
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
				FDabdabaSavedMove* Saved = static_cast<FDabdabaSavedMove*>(Move.Get());
				Saved->StartStamina = FMath::Max(0.f, Saved->StartStamina + Delta);
				Saved->bStartExhausted = bServerExhausted;
			}
		}
	}
	Super::ClientHandleMoveResponse(MoveResponse);
}

void UDabdabaCharacterMovementComponent::ServerMove_PerformMovement(const FCharacterNetworkMoveData& MoveData)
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
	const UDabdabaCharacterSettings* Settings = GetDefault<UDabdabaCharacterSettings>();
	FDabdabaMoveValidator::FLimits Limits;
	Limits.SpeedTolerance = Settings->SpeedTolerance;
	Limits.TeleportDistance = Settings->TeleportDistance;
	Limits.DecayPerSecond = Settings->ViolationDecayPerSecond;
	Limits.ScoreLimit = Settings->ViolationLimit;

	// Knockback and falls can carry a character faster than its legs.
	const float Allowed = FMath::Max(GetMaxSpeed(), static_cast<float>(Velocity.Size2D()));
	const FDabdabaMoveValidator::EVerdict Verdict = Validator.CheckMove(MoveData.Location, UpdatedComponent->GetComponentLocation(), MoveData.TimeStamp, Allowed, Limits);
	if (Verdict != FDabdabaMoveValidator::EVerdict::Ok && Validator.IsOverLimit(Limits))
	{
		AController* Controller = CharacterOwner->GetController();
		const float Score = Validator.GetScore();
		const int32 Violations = Validator.GetViolationCount();
		Validator = FDabdabaMoveValidator();
		if (ADabdabaGameMode* GameMode = GetWorld()->GetAuthGameMode<ADabdabaGameMode>())
		{
			GameMode->HandleMovementViolation(Controller, Score, Violations);
		}
	}
}
