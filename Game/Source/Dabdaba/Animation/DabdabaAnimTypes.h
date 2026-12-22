// Copyright DABDABA. All rights reserved.
//
// Rows of data/tables/animations.json (generated as Animations.json and AnimSettings.json), and the bridge from
// the settings row to the engine-free rules in Rules/AnimRules.h.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "Rules/AnimRules.h"

#include <vector>

#include "DabdabaAnimTypes.generated.h"

namespace DabdabaAnimTables
{
	inline const FName Clips(TEXT("Animations"));
	inline const FName Settings(TEXT("AnimSettings"));
}

/** One animation of the catalogue: a clip, a pose database, a blend space or a procedural layer. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaAnimRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation") FString Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation") FString DisplayName;
	/** locomotion, procedural, vehicle, jobs, social, combat, arrest, injury, history, crowd or face. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation") FString Set;
	/** database, montage, sequence, blendspace, set or procedural. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation") FString Kind;
	/** FullBody, UpperBody, Layer or Face: the montage slot it plays in. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation") FString Slot;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation") bool bLoop = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation") float DurationS = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation") bool bRootMotion = false;
	/** gasp, mocap, fab, metahuman or procedural. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation") FString Source;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation") FString Pack;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation") int32 Priority = 1;
	/** Package path; empty for procedural layers. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation") FString Asset;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation") bool bPlayerCanRequest = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation") bool bAllowedInVehicle = false;
	/** none, fight or army. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation") FString Violence;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation") FString Period;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation") TArray<FString> UsedBy;
};

/** The single settings row of animations.json: thresholds for the rules and the skeleton's bone names. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaAnimSettingsRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gait") float WalkFrom = 10.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gait") float JogFrom = 250.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gait") float RunFrom = 420.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gait") float SprintFrom = 560.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gait") float GaitHysteresis = 25.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gait") float SprintStaminaMin = 0.15f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Events") float PivotFromDeg = 130.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Events") float PivotMinSpeed = 150.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Events") float TurnInPlaceFromDeg = 70.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Events") float HeavyLandSpeed = 700.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stride") float PlayRateMin = 0.8f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stride") float PlayRateMax = 1.2f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lean") float LeanMaxRollDeg = 12.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lean") float LeanMaxPitchDeg = 8.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lean") float LeanHalfLifeS = 0.15f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Feet") float FootMaxStepCm = 45.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Feet") float FootFadeSpeed = 450.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Feet") float FootHalfLifeS = 0.08f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Feet") float FootTraceUpCm = 50.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Feet") float FootTraceDownCm = 75.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look") float LookSpineYawDeg = 20.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look") float LookNeckYawDeg = 30.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look") float LookHeadYawDeg = 45.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look") float LookPitchUpDeg = 35.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look") float LookPitchDownDeg = 40.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look") float LookFadeFromDeg = 110.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look") float LookFadeToDeg = 150.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look") float LookHalfLifeS = 0.2f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look") float LookRangeM = 6.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hits") float HitMaxDeg = 18.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hits") float HitFrequencyHz = 3.5f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hits") float HitDamping = 0.45f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicles") float TwoWheelerMaxLeanDeg = 40.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicles") float RiderExtraLean = 0.15f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vehicles") float SteeringRadiusCm = 19.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bones") FString BonePelvis = TEXT("pelvis");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bones") FString BoneSpine = TEXT("spine_03");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bones") FString BoneChest = TEXT("spine_05");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bones") FString BoneNeck = TEXT("neck_01");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bones") FString BoneHead = TEXT("head");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bones") FString BoneThighL = TEXT("thigh_l");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bones") FString BoneCalfL = TEXT("calf_l");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bones") FString BoneFootL = TEXT("foot_l");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bones") FString BoneThighR = TEXT("thigh_r");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bones") FString BoneCalfR = TEXT("calf_r");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bones") FString BoneFootR = TEXT("foot_r");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bones") FString BoneClavicleL = TEXT("clavicle_l");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bones") FString BoneClavicleR = TEXT("clavicle_r");
};

/** The gait the animation shows (finer than the movement component's walk, jog and sprint). */
UENUM(BlueprintType)
enum class EDabdabaAnimGait : uint8
{
	Idle,
	Walk,
	Jog,
	Run,
	Sprint
};

UENUM(BlueprintType)
enum class EDabdabaLocomotionEvent : uint8
{
	None,
	Start,
	Stop,
	Pivot,
	TurnInPlace,
	Land
};

namespace DabdabaAnim
{
	DABDABA_API dabdaba::rules::anim::FGaitSpeeds GaitSpeeds(const FDabdabaAnimSettingsRow& S);
	DABDABA_API dabdaba::rules::anim::FLocomotionLimits LocomotionLimits(const FDabdabaAnimSettingsRow& S);
	DABDABA_API dabdaba::rules::anim::FLookAtLimits LookAtLimits(const FDabdabaAnimSettingsRow& S);
	DABDABA_API dabdaba::rules::anim::FAnimDef ToDef(const FDabdabaAnimRow& Row);

	/** The settings row, or defaults when the table is not loaded (editor previews, tests). */
	DABDABA_API const FDabdabaAnimSettingsRow& Settings(const UObject* WorldContext);
	DABDABA_API std::vector<dabdaba::rules::anim::FAnimDef> LoadDefs(const UObject* WorldContext);
	DABDABA_API const FDabdabaAnimRow* FindRow(const UObject* WorldContext, FName Id);

	/** "Pkg/Path/Name" becomes "Pkg/Path/Name.Name". */
	DABDABA_API FSoftObjectPath AssetPath(const FString& PackagePath);
}
