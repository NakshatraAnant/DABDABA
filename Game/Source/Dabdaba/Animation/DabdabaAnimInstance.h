// Copyright DABDABA. All rights reserved.
//
// The anim instance behind ABP_DabdabaCharacter (docs/manual/M16_animation.md). Each frame it reads the
// character, works out gait, locomotion events, stride warping, lean, foot placement, look-at, breathing,
// shivering, hit flinches and vehicle poses with Rules/AnimRules.h, and leaves the results in properties the
// Animation Blueprint and FAnimNode_DabdabaProceduralLayer read. What runs depends on the graphics tier and
// distance (AnimLodFor). Animation is cosmetic: nothing here changes damage, money, arrests or evidence.

#pragma once

#include "Animation/AnimInstance.h"
#include "Animation/DabdabaAnimTypes.h"
#include "CoreMinimal.h"
#include "Rules/AnimRules.h"

#include "DabdabaAnimInstance.generated.h"

class ADabdabaCharacter;

/** Everything the procedural layer node needs this frame, in degrees and centimetres. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaProceduralPose
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Procedural") float LeanRollDeg = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Procedural") float LeanPitchDeg = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Procedural") float PelvisOffsetZ = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Procedural") float LeftFootOffsetZ = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Procedural") float RightFootOffsetZ = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Procedural") float LeftFootPitchDeg = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Procedural") float LeftFootRollDeg = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Procedural") float RightFootPitchDeg = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Procedural") float RightFootRollDeg = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Procedural") float FootAlpha = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Procedural") float SpineYawDeg = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Procedural") float NeckYawDeg = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Procedural") float HeadYawDeg = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Procedural") float HeadPitchDeg = 0.f;
	/** 0..1 chest lift from breathing. */
	UPROPERTY(BlueprintReadOnly, Category = "Procedural") float Breath = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Procedural") float Shiver = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Procedural") float Slump = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Procedural") float HitPitchDeg = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Procedural") float HitRollDeg = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Procedural") float HitYawDeg = 0.f;
	/** Extra body lean on a two-wheeler, on top of the bike's own lean. */
	UPROPERTY(BlueprintReadOnly, Category = "Procedural") float RiderLeanDeg = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Procedural") float CabinRollDeg = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Procedural") float CabinPitchDeg = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Procedural") bool bFootIK = false;
	UPROPERTY(BlueprintReadOnly, Category = "Procedural") bool bLookAt = false;
	UPROPERTY(BlueprintReadOnly, Category = "Procedural") bool bBody = false;
	UPROPERTY(BlueprintReadOnly, Category = "Procedural") bool bHits = false;
};

UCLASS(Transient, Blueprintable)
class DABDABA_API UDabdabaAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

	/** Starts a flinch. FromWorldDirection points from the character towards where the hit came from. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Animation")
	void AddHitReaction(FVector FromWorldDirection, float Strength);

	/** Makes the character look at an actor (a story speaker, a customer). None goes back to looking around. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Animation")
	void SetLookAtActor(AActor* Target);

	/** In a cutscene or conversation: full quality whatever the distance. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Animation")
	void SetInStoryScene(bool bInScene) { bInStoryScene = bInScene; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Animation")
	FString DescribeForDebug() const;

	// ---- read by the Animation Blueprint
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion") float SpeedCmS = 0.f;
	/** Travel direction against facing, -180..180. */
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion") float DirectionDeg = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion") EDabdabaAnimGait Gait = EDabdabaAnimGait::Idle;
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion") EDabdabaLocomotionEvent LastEvent = EDabdabaLocomotionEvent::None;
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion") bool bHeavyLand = false;
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion") float PlayRate = 1.f;
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion") float StrideScale = 1.f;
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion") float TurnInPlaceDeg = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion") bool bFalling = false;
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion") bool bCrouched = false;
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion") bool bLimp = false;
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion") bool bDowned = false;
	/** Arrest states drive their own layers: hands raised, wrists cuffed behind the back. */
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion") bool bHandsUp = false;
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion") bool bCuffed = false;
	/** True on tiers and distances where the pose search (motion matching) branch runs; otherwise blend spaces. */
	UPROPERTY(BlueprintReadOnly, Category = "Locomotion") bool bMotionMatching = false;

	UPROPERTY(BlueprintReadOnly, Category = "Vehicle") bool bInVehicle = false;
	UPROPERTY(BlueprintReadOnly, Category = "Vehicle") bool bOnTwoWheeler = false;
	UPROPERTY(BlueprintReadOnly, Category = "Vehicle") float BikeLeanDeg = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Vehicle") float SteeringWheelDeg = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Vehicle") FVector LeftHandOnWheel = FVector::ZeroVector;
	UPROPERTY(BlueprintReadOnly, Category = "Vehicle") FVector RightHandOnWheel = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Procedural") FDabdabaProceduralPose Procedural;
	UPROPERTY(BlueprintReadOnly, Category = "Procedural") bool bClothSim = false;
	UPROPERTY(BlueprintReadOnly, Category = "Procedural") bool bFacial = false;
	UPROPERTY(BlueprintReadOnly, Category = "Procedural") int32 UpdateEvery = 1;

	/** Console: Dabdaba.Anim.Debug 1 prints this character's animation state on screen. */
	static bool IsDebugOn();

private:
	void UpdateLod();
	void UpdateLocomotion(const ADabdabaCharacter& Character, float DeltaSeconds);
	void UpdateFeet(const ADabdabaCharacter& Character, float DeltaSeconds);
	void UpdateLookAt(const ADabdabaCharacter& Character, float DeltaSeconds);
	void UpdateBody(const ADabdabaCharacter& Character, float DeltaSeconds);
	void UpdateVehicle(const ADabdabaCharacter& Character, float DeltaSeconds);
	AActor* PickLookTarget(const ADabdabaCharacter& Character) const;

	TWeakObjectPtr<ADabdabaCharacter> CharacterPtr;
	TWeakObjectPtr<AActor> ExplicitLookTarget;
	TWeakObjectPtr<AActor> AutoLookTarget;
	bool bInStoryScene = false;
	dabdaba::rules::anim::EGait RulesGait = dabdaba::rules::anim::EGait::Idle;
	dabdaba::rules::anim::FAnimLod Lod;
	dabdaba::rules::anim::FHitReaction Hits;
	dabdaba::rules::anim::FSpring LeanRoll, LeanPitch, PelvisZ, LeftFootZ, RightFootZ, LookYaw, LookPitch;
	FVector PreviousVelocity = FVector::ZeroVector;
	FVector PreviousVehicleVelocity = FVector::ZeroVector;
	float PreviousSpeed = 0.f;
	float PreviousHealth = -1.f;
	bool bWasFalling = false;
	float FallSpeed = 0.f;
	double Clock = 0.0;
	double NextLookSearch = 0.0;
	uint32 FrameCounter = 0;
};
