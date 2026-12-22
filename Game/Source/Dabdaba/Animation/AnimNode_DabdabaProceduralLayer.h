// Copyright DABDABA. All rights reserved.
//
// One Animation Blueprint node that adds every procedural layer of UDabdabaAnimInstance on top of the clips:
// pelvis drop and two-bone foot IK for kerbs, stairs and slopes; lean into turns; look-at over spine, neck and
// head; breathing, shivering and tired slump; hit flinches; rider lean and cabin sway. It works in component space
// and takes its axes from the actor, so it does not depend on which way the mesh was imported.

#pragma once

#include "Animation/DabdabaAnimInstance.h"
#include "BoneControllers/AnimNode_SkeletalControlBase.h"
#include "BoneContainer.h"
#include "CoreMinimal.h"

#include "AnimNode_DabdabaProceduralLayer.generated.h"

USTRUCT(BlueprintInternalUseOnly)
struct DABDABA_API FAnimNode_DabdabaProceduralLayer : public FAnimNode_SkeletalControlBase
{
	GENERATED_BODY()

	FAnimNode_DabdabaProceduralLayer();

	/** Wire UDabdabaAnimInstance::Procedural into this pin. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Procedural", meta = (PinShownByDefault))
	FDabdabaProceduralPose Pose;

	UPROPERTY(EditAnywhere, Category = "Bones") FBoneReference Pelvis;
	UPROPERTY(EditAnywhere, Category = "Bones") FBoneReference Spine;
	UPROPERTY(EditAnywhere, Category = "Bones") FBoneReference Chest;
	UPROPERTY(EditAnywhere, Category = "Bones") FBoneReference Neck;
	UPROPERTY(EditAnywhere, Category = "Bones") FBoneReference Head;
	UPROPERTY(EditAnywhere, Category = "Bones") FBoneReference ThighL;
	UPROPERTY(EditAnywhere, Category = "Bones") FBoneReference CalfL;
	UPROPERTY(EditAnywhere, Category = "Bones") FBoneReference FootL;
	UPROPERTY(EditAnywhere, Category = "Bones") FBoneReference ThighR;
	UPROPERTY(EditAnywhere, Category = "Bones") FBoneReference CalfR;
	UPROPERTY(EditAnywhere, Category = "Bones") FBoneReference FootR;

	/** Degrees of shiver at full strength, and how fast it shakes. */
	UPROPERTY(EditAnywhere, Category = "Procedural") float ShiverDeg = 1.5f;
	UPROPERTY(EditAnywhere, Category = "Procedural") float ShiverHz = 9.f;
	/** Degrees the chest lifts at a full breath, and the head drops at a full slump. */
	UPROPERTY(EditAnywhere, Category = "Procedural") float BreathDeg = 2.5f;
	UPROPERTY(EditAnywhere, Category = "Procedural") float SlumpDeg = 10.f;

	// FAnimNode_SkeletalControlBase
	virtual void UpdateInternal(const FAnimationUpdateContext& Context) override;
	virtual void EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms) override;
	virtual bool IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones) override;
	virtual void GatherDebugData(FNodeDebugData& DebugData) override;

private:
	virtual void InitializeBoneReferences(const FBoneContainer& RequiredBones) override;

	float Seconds = 0.f;
};
