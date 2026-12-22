// Copyright DABDABA. All rights reserved.

#include "Animation/DabdabaAnimInstance.h"

#include "Character/DabdabaCharacter.h"
#include "Character/DabdabaCharacterMovementComponent.h"
#include "Character/DabdabaCharacterTypes.h"
#include "Character/DabdabaInjuryComponent.h"
#include "Character/DabdabaNeedsComponent.h"
#include "CollisionQueryParams.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Law/DabdabaArrestComponent.h"
#include "Look/DabdabaCharacterLookComponent.h"
#include "Platform/DabdabaGraphicsTierSubsystem.h"
#include "Vehicles/DabdabaTwoWheelerComponent.h"
#include "World/DabdabaWeatherSubsystem.h"

namespace
{
	using namespace dabdaba::rules::anim;

	TAutoConsoleVariable<int32> CVarAnimDebug(TEXT("Dabdaba.Anim.Debug"), 0,
		TEXT("1 prints each nearby character's animation state (gait, event, LOD, lean, feet, look-at, breathing)."), ECVF_Cheat);

	EDabdabaAnimGait ToGait(EGait G) { return static_cast<EDabdabaAnimGait>(static_cast<uint8>(G)); }
	EDabdabaLocomotionEvent ToEvent(ELocomotionEvent E) { return static_cast<EDabdabaLocomotionEvent>(static_cast<uint8>(E)); }

	EAnimTier TierOf(const UObject* Context)
	{
		const UWorld* World = Context ? Context->GetWorld() : nullptr;
		const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		const UDabdabaGraphicsTierSubsystem* Tiers = GameInstance ? GameInstance->GetSubsystem<UDabdabaGraphicsTierSubsystem>() : nullptr;
		if (!Tiers)
		{
			return EAnimTier::High;
		}
		switch (Tiers->GetTier())
		{
		case EDabdabaGraphicsTier::Standard: return EAnimTier::Standard;
		case EDabdabaGraphicsTier::High: return EAnimTier::High;
		case EDabdabaGraphicsTier::Ultra: return EAnimTier::Ultra;
		}
		return EAnimTier::High;
	}

	FFootTrace TraceFoot(const UWorld& World, const FVector& Foot, float Up, float Down, const AActor* Ignore)
	{
		FFootTrace Out;
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(DabdabaFootTrace), false, Ignore);
		const FVector Start = Foot + FVector(0.f, 0.f, Up);
		const FVector End = Foot - FVector(0.f, 0.f, Down);
		if (World.LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params))
		{
			Out.bHit = true;
			Out.GroundZ = Hit.ImpactPoint.Z;
			Out.GroundNormal = {Hit.ImpactNormal.X, Hit.ImpactNormal.Y, Hit.ImpactNormal.Z};
		}
		return Out;
	}
}

bool UDabdabaAnimInstance::IsDebugOn()
{
	return CVarAnimDebug.GetValueOnGameThread() != 0;
}

void UDabdabaAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	CharacterPtr = Cast<ADabdabaCharacter>(TryGetPawnOwner());
	Hits = {};
	PreviousHealth = -1.f;
}

void UDabdabaAnimInstance::AddHitReaction(FVector FromWorldDirection, float Strength)
{
	const ADabdabaCharacter* Character = CharacterPtr.Get();
	if (!Character || !Lod.bHitReactions)
	{
		return;
	}
	const FVector Local = Character->GetActorTransform().InverseTransformVectorNoScale(FromWorldDirection.GetSafeNormal());
	const FDabdabaAnimSettingsRow& S = DabdabaAnim::Settings(this);
	Hits = AddHit(Hits, FV3{Local.X, Local.Y, Local.Z}, Strength, S.HitMaxDeg);
}

void UDabdabaAnimInstance::SetLookAtActor(AActor* Target)
{
	ExplicitLookTarget = Target;
}

void UDabdabaAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	ADabdabaCharacter* Character = CharacterPtr.Get();
	if (!Character)
	{
		CharacterPtr = Cast<ADabdabaCharacter>(TryGetPawnOwner());
		return;
	}
	Clock += DeltaSeconds;
	++FrameCounter;

	UpdateLod();
	UpdateLocomotion(*Character, DeltaSeconds);
	UpdateVehicle(*Character, DeltaSeconds);
	UpdateFeet(*Character, DeltaSeconds);
	UpdateLookAt(*Character, DeltaSeconds);
	UpdateBody(*Character, DeltaSeconds);

	if (IsDebugOn() && GEngine && Character->GetNetMode() != NM_DedicatedServer)
	{
		GEngine->AddOnScreenDebugMessage(static_cast<uint64>(Character->GetUniqueID()), 0.f, FColor::Cyan, DescribeForDebug());
	}
}

void UDabdabaAnimInstance::UpdateLod()
{
	const ADabdabaCharacter* Character = CharacterPtr.Get();
	FAnimLodInput In;
	In.Tier = TierOf(this);
	In.bLocallyControlled = Character && Character->IsLocallyControlled();
	In.bInStoryScene = bInStoryScene;
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	In.bOnScreen = Mesh && Mesh->WasRecentlyRendered(0.2f);
	if (Character && Character->GetNetMode() == NM_DedicatedServer)
	{
		In.bOnScreen = false; // the server keeps montages and root motion only
	}
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	In.DistanceM = Camera && Character ? FVector::Dist(Camera->GetCameraLocation(), Character->GetActorLocation()) / 100.0 : 0.0;
	Lod = AnimLodFor(In);

	UpdateEvery = Lod.UpdateEvery;
	bMotionMatching = Lod.bMotionMatching;
	bClothSim = Lod.bClothSim;
	bFacial = Lod.bFacial;
	Procedural.bFootIK = Lod.bFootIK;
	Procedural.bLookAt = Lod.bLookAt;
	Procedural.bBody = Lod.bProceduralBody;
	Procedural.bHits = Lod.bHitReactions;
}

void UDabdabaAnimInstance::UpdateLocomotion(const ADabdabaCharacter& Character, float DeltaSeconds)
{
	const FDabdabaAnimSettingsRow& S = DabdabaAnim::Settings(this);
	const UCharacterMovementComponent* Move = Character.GetCharacterMovement();
	const FVector Velocity = Character.GetVelocity();
	SpeedCmS = Velocity.Size2D();
	DirectionDeg = SpeedCmS > 1.f ? FRotator::NormalizeAxis(Velocity.Rotation().Yaw - Character.GetActorRotation().Yaw) : 0.f;
	bFalling = Move && Move->IsFalling();
	bCrouched = Character.bIsCrouched;
	if (bFalling)
	{
		FallSpeed = Velocity.Z;
	}

	float StaminaShare = 1.f;
	if (const UDabdabaCharacterMovementComponent* DMove = Character.GetDabdabaMovement())
	{
		StaminaShare = DMove->GetMaxStamina() > 0.f ? DMove->GetStamina() / DMove->GetMaxStamina() : 1.f;
	}
	RulesGait = PickGait(SpeedCmS, RulesGait, StaminaShare, DabdabaAnim::GaitSpeeds(S));
	Gait = ToGait(RulesGait);

	FLocomotionInput In;
	In.SpeedCmS = SpeedCmS;
	In.PreviousSpeedCmS = PreviousSpeed;
	const FVector Accel = Move ? Move->GetCurrentAcceleration() : FVector::ZeroVector;
	In.bHasInput = Accel.SizeSquared2D() > 1.f;
	In.InputAgainstVelocityDeg = (In.bHasInput && SpeedCmS > 1.f)
		? FMath::RadiansToDegrees(FMath::Atan2(FVector::CrossProduct(Velocity.GetSafeNormal2D(), Accel.GetSafeNormal2D()).Z, FVector::DotProduct(Velocity.GetSafeNormal2D(), Accel.GetSafeNormal2D())))
		: 0.f;
	In.AimOffsetDeg = FRotator::NormalizeAxis(Character.GetControlRotation().Yaw - Character.GetActorRotation().Yaw);
	In.bWasFalling = bWasFalling;
	In.bFalling = bFalling;
	In.FallSpeedCmS = FallSpeed;
	const ELocomotionEvent Event = DetectLocomotionEvent(In, DabdabaAnim::LocomotionLimits(S));
	if (Event != ELocomotionEvent::None)
	{
		LastEvent = ToEvent(Event);
		bHeavyLand = Event == ELocomotionEvent::Land && IsHeavyLand(FallSpeed, DabdabaAnim::LocomotionLimits(S));
	}
	TurnInPlaceDeg = Event == ELocomotionEvent::TurnInPlace ? In.AimOffsetDeg : 0.f;

	const FStrideWarp Warp = StrideWarp(SpeedCmS, ClipSpeed(RulesGait), S.PlayRateMin, S.PlayRateMax);
	PlayRate = Warp.PlayRate;
	StrideScale = Warp.StrideScale;

	// Lean from the change of velocity, in the character's frame.
	const FVector DeltaV = DeltaSeconds > 0.f ? (Velocity - PreviousVelocity) / DeltaSeconds : FVector::ZeroVector;
	const FVector LocalAccel = Character.GetActorTransform().InverseTransformVectorNoScale(DeltaV);
	const FLean Lean = LeanFromAcceleration(LocalAccel.Y, LocalAccel.X, SpeedCmS, S.LeanMaxRollDeg, S.LeanMaxPitchDeg);
	LeanRoll = StepSpring(LeanRoll, bFalling ? 0.0 : Lean.RollDeg, S.LeanHalfLifeS, DeltaSeconds);
	LeanPitch = StepSpring(LeanPitch, bFalling ? 0.0 : Lean.PitchDeg, S.LeanHalfLifeS, DeltaSeconds);
	Procedural.LeanRollDeg = LeanRoll.Value;
	Procedural.LeanPitchDeg = LeanPitch.Value;

	PreviousVelocity = Velocity;
	PreviousSpeed = SpeedCmS;
	bWasFalling = bFalling;
}

void UDabdabaAnimInstance::UpdateFeet(const ADabdabaCharacter& Character, float DeltaSeconds)
{
	const FDabdabaAnimSettingsRow& S = DabdabaAnim::Settings(this);
	FFootPlacement Target;
	Target.Alpha = 0.0;
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	const UWorld* World = GetWorld();
	if (Lod.bFootIK && !bInVehicle && Mesh && World && FrameCounter % static_cast<uint32>(FMath::Max(1, UpdateEvery)) == 0)
	{
		const float HalfHeight = Character.GetCapsuleComponent() ? Character.GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
		const double BaseZ = Character.GetActorLocation().Z - HalfHeight;
		const FFootTrace Left = TraceFoot(*World, Mesh->GetSocketLocation(FName(*S.BoneFootL)), S.FootTraceUpCm, S.FootTraceDownCm, &Character);
		const FFootTrace Right = TraceFoot(*World, Mesh->GetSocketLocation(FName(*S.BoneFootR)), S.FootTraceUpCm, S.FootTraceDownCm, &Character);
		Target = PlaceFeet(Left, Right, BaseZ, SpeedCmS, !bFalling, S.FootMaxStepCm, S.FootFadeSpeed);
		Procedural.LeftFootPitchDeg = Target.LeftPitchDeg;
		Procedural.LeftFootRollDeg = Target.LeftRollDeg;
		Procedural.RightFootPitchDeg = Target.RightPitchDeg;
		Procedural.RightFootRollDeg = Target.RightRollDeg;
		Procedural.FootAlpha = Target.Alpha;
	}
	else if (!Lod.bFootIK || bInVehicle)
	{
		Procedural.FootAlpha = 0.f;
	}
	PelvisZ = StepSpring(PelvisZ, Target.PelvisOffsetZ * Target.Alpha, S.FootHalfLifeS, DeltaSeconds);
	LeftFootZ = StepSpring(LeftFootZ, Target.LeftOffsetZ * Target.Alpha, S.FootHalfLifeS, DeltaSeconds);
	RightFootZ = StepSpring(RightFootZ, Target.RightOffsetZ * Target.Alpha, S.FootHalfLifeS, DeltaSeconds);
	Procedural.PelvisOffsetZ = PelvisZ.Value;
	Procedural.LeftFootOffsetZ = LeftFootZ.Value;
	Procedural.RightFootOffsetZ = RightFootZ.Value;
}

AActor* UDabdabaAnimInstance::PickLookTarget(const ADabdabaCharacter& Character) const
{
	// The nearest other player in front, within range: people glance at whoever comes close.
	const FDabdabaAnimSettingsRow& S = DabdabaAnim::Settings(this);
	const AGameStateBase* GameState = GetWorld() ? GetWorld()->GetGameState() : nullptr;
	if (!GameState)
	{
		return nullptr;
	}
	AActor* Best = nullptr;
	double BestDist = S.LookRangeM * 100.0;
	for (const APlayerState* Player : GameState->PlayerArray)
	{
		APawn* Pawn = Player ? Player->GetPawn() : nullptr;
		if (!Pawn || Pawn == &Character)
		{
			continue;
		}
		const FVector To = Pawn->GetActorLocation() - Character.GetActorLocation();
		const double Dist = To.Size();
		if (Dist < BestDist && FVector::DotProduct(To.GetSafeNormal2D(), Character.GetActorForwardVector()) > -0.2)
		{
			Best = Pawn;
			BestDist = Dist;
		}
	}
	return Best;
}

void UDabdabaAnimInstance::UpdateLookAt(const ADabdabaCharacter& Character, float DeltaSeconds)
{
	const FDabdabaAnimSettingsRow& S = DabdabaAnim::Settings(this);
	double Yaw = 0.0;
	double Pitch = 0.0;
	bool bHasTarget = false;
	if (Lod.bLookAt && !bDowned)
	{
		if (Character.IsLocallyControlled() && !bInVehicle && !ExplicitLookTarget.IsValid())
		{
			// The player's own character looks where the camera looks.
			const FRotator Delta = (Character.GetControlRotation() - Character.GetActorRotation()).GetNormalized();
			Yaw = Delta.Yaw;
			Pitch = Delta.Pitch;
			bHasTarget = true;
		}
		else
		{
			if (Clock >= NextLookSearch)
			{
				NextLookSearch = Clock + 0.5;
				AutoLookTarget = PickLookTarget(Character);
			}
			const AActor* Target = ExplicitLookTarget.IsValid() ? ExplicitLookTarget.Get() : AutoLookTarget.Get();
			if (Target)
			{
				const FVector Eyes = Character.GetPawnViewLocation();
				const FVector Aim = Target->IsA<APawn>() ? Cast<APawn>(Target)->GetPawnViewLocation() : Target->GetActorLocation();
				const FRotator Delta = ((Aim - Eyes).Rotation() - Character.GetActorRotation()).GetNormalized();
				Yaw = Delta.Yaw;
				Pitch = Delta.Pitch;
				bHasTarget = true;
			}
		}
	}
	const FLookAt Look = SpreadLookAt(bHasTarget ? Yaw : 0.0, bHasTarget ? Pitch : 0.0, DabdabaAnim::LookAtLimits(S));
	// Ease the whole look, so heads turn rather than snap.
	LookYaw = StepSpring(LookYaw, Look.SpineYawDeg + Look.NeckYawDeg + Look.HeadYawDeg, S.LookHalfLifeS, DeltaSeconds);
	LookPitch = StepSpring(LookPitch, Look.HeadPitchDeg, S.LookHalfLifeS, DeltaSeconds);
	const double Total = S.LookSpineYawDeg + S.LookNeckYawDeg + S.LookHeadYawDeg;
	Procedural.SpineYawDeg = LookYaw.Value * S.LookSpineYawDeg / Total;
	Procedural.NeckYawDeg = LookYaw.Value * S.LookNeckYawDeg / Total;
	Procedural.HeadYawDeg = LookYaw.Value * S.LookHeadYawDeg / Total;
	Procedural.HeadPitchDeg = LookPitch.Value;
}

void UDabdabaAnimInstance::UpdateBody(const ADabdabaCharacter& Character, float DeltaSeconds)
{
	const FDabdabaAnimSettingsRow& S = DabdabaAnim::Settings(this);
	FBodyInput In;
	if (const UDabdabaCharacterMovementComponent* DMove = Character.GetDabdabaMovement())
	{
		In.StaminaShare = DMove->GetMaxStamina() > 0.f ? DMove->GetStamina() / DMove->GetMaxStamina() : 1.f;
		In.bExerting = DMove->IsSprinting();
	}
	if (const UDabdabaNeedsComponent* Needs = Character.GetNeeds())
	{
		In.Tiredness = 1.0 - FMath::Clamp(Needs->GetNeed(EDabdabaNeed::Energy) / 100.0, 0.0, 1.0);
	}
	if (const UDabdabaCharacterLookComponent* Look = Character.FindComponentByClass<UDabdabaCharacterLookComponent>())
	{
		In.Wetness = Look->GetWet();
	}
	if (const UDabdabaWeatherSubsystem* Weather = GetWorld() ? GetWorld()->GetSubsystem<UDabdabaWeatherSubsystem>() : nullptr)
	{
		In.AirTemperatureC = Weather->GetTemperatureC();
	}
	const UDabdabaInjuryComponent* Injuries = Character.GetInjuries();
	In.bInjured = Injuries && (Injuries->HasFracturedLeg() || Injuries->IsBleeding());
	bLimp = Injuries && Injuries->HasFracturedLeg();
	bDowned = Character.IsDowned();
	if (const UDabdabaArrestComponent* Arrest = Character.FindComponentByClass<UDabdabaArrestComponent>())
	{
		bHandsUp = Arrest->IsHandsUp();
		bCuffed = Arrest->IsCuffed();
	}

	const FBodyPose Pose = BodyPoseFrom(In);
	Procedural.Breath = Lod.bProceduralBody ? BreathAt(Pose, Clock) : 0.f;
	Procedural.Shiver = Lod.bProceduralBody ? Pose.Shiver : 0.f;
	Procedural.Slump = Lod.bProceduralBody ? Pose.Slump : 0.f;

	// A drop in health that nothing else reported still gets a small flinch (falls, crashes, bleeding ticks).
	const float Health = Character.GetHealth();
	if (PreviousHealth >= 0.f && Health < PreviousHealth - 1.f && Character.GetMaxHealth() > 0.f)
	{
		const float Share = FMath::Clamp((PreviousHealth - Health) / Character.GetMaxHealth() * 4.f, 0.2f, 1.f);
		Hits = AddHit(Hits, FV3{1.0, 0.0, 0.0}, Share, S.HitMaxDeg);
	}
	PreviousHealth = Health;
	Hits = StepHitReaction(Hits, DeltaSeconds, S.HitFrequencyHz, S.HitDamping);
	Procedural.HitPitchDeg = Lod.bHitReactions ? Hits.Pitch.Value : 0.f;
	Procedural.HitRollDeg = Lod.bHitReactions ? Hits.Roll.Value : 0.f;
	Procedural.HitYawDeg = Lod.bHitReactions ? Hits.Yaw.Value : 0.f;
}

void UDabdabaAnimInstance::UpdateVehicle(const ADabdabaCharacter& Character, float DeltaSeconds)
{
	const FDabdabaAnimSettingsRow& S = DabdabaAnim::Settings(this);
	const AActor* Vehicle = Character.GetCurrentVehicle();
	bInVehicle = Vehicle != nullptr;
	const UDabdabaTwoWheelerComponent* TwoWheeler = Vehicle ? Vehicle->FindComponentByClass<UDabdabaTwoWheelerComponent>() : nullptr;
	bOnTwoWheeler = TwoWheeler != nullptr;
	if (!Vehicle)
	{
		BikeLeanDeg = 0.f;
		Procedural.RiderLeanDeg = 0.f;
		Procedural.CabinRollDeg = 0.f;
		Procedural.CabinPitchDeg = 0.f;
		SteeringWheelDeg = 0.f;
		PreviousVehicleVelocity = FVector::ZeroVector;
		return;
	}

	const FVector Velocity = Vehicle->GetVelocity();
	const double Speed = Velocity.Size2D();
	const FVector Local = DeltaSeconds > 0.f ? Vehicle->GetActorTransform().InverseTransformVectorNoScale((Velocity - PreviousVehicleVelocity) / DeltaSeconds) : FVector::ZeroVector;
	PreviousVehicleVelocity = Velocity;
	const UPrimitiveComponent* Root = Cast<UPrimitiveComponent>(Vehicle->GetRootComponent());
	const double YawRateDegS = Root ? Root->GetPhysicsAngularVelocityInDegrees().Z : 0.0;

	if (TwoWheeler)
	{
		BikeLeanDeg = TwoWheeler->GetLeanDegrees();
		Procedural.RiderLeanDeg = RiderBodyLeanDeg(BikeLeanDeg, S.RiderExtraLean) - BikeLeanDeg;
		Procedural.CabinRollDeg = 0.f;
		Procedural.CabinPitchDeg = 0.f;
		SteeringWheelDeg = 0.f;
		return;
	}

	// Steering wheel angle from the turn the car is making (bicycle model, 2.5 m wheelbase, 15:1 steering).
	const double RoadWheelDeg = Speed > 50.0 ? FMath::RadiansToDegrees(FMath::Atan(FMath::DegreesToRadians(YawRateDegS) * 250.0 / Speed)) : 0.0;
	SteeringWheelDeg = FMath::Clamp(RoadWheelDeg * 15.0, -450.0, 450.0);
	FV3 Left, Right;
	SteeringWheelHands(SteeringWheelDeg, S.SteeringRadiusCm, Left, Right);
	LeftHandOnWheel = FVector(Left.X, Left.Y, Left.Z);
	RightHandOnWheel = FVector(Right.X, Right.Y, Right.Z);
	const FLean Sway = CabinSway(Local.Y, Local.X);
	Procedural.CabinRollDeg = Sway.RollDeg;
	Procedural.CabinPitchDeg = Sway.PitchDeg;
	Procedural.RiderLeanDeg = 0.f;
	BikeLeanDeg = 0.f;
}

FString UDabdabaAnimInstance::DescribeForDebug() const
{
	const ADabdabaCharacter* Character = CharacterPtr.Get();
	return FString::Printf(TEXT("%s  %s %.0f cm/s rate %.2f stride %.2f  event %d  LOD every %d MM %d IK %d look %d  lean %.1f/%.1f  pelvis %.1f  look %.0f/%.0f  breath %.2f shiver %.2f  hit %.1f  bike %.1f wheel %.0f"),
		Character ? *Character->GetName() : TEXT("?"), ANSI_TO_TCHAR(dabdaba::rules::anim::GaitName(RulesGait)), SpeedCmS, PlayRate, StrideScale,
		static_cast<int32>(LastEvent), UpdateEvery, bMotionMatching ? 1 : 0, Procedural.bFootIK ? 1 : 0, Procedural.bLookAt ? 1 : 0,
		Procedural.LeanRollDeg, Procedural.LeanPitchDeg, Procedural.PelvisOffsetZ, Procedural.HeadYawDeg + Procedural.NeckYawDeg + Procedural.SpineYawDeg,
		Procedural.HeadPitchDeg, Procedural.Breath, Procedural.Shiver, Procedural.HitPitchDeg, BikeLeanDeg, SteeringWheelDeg);
}
