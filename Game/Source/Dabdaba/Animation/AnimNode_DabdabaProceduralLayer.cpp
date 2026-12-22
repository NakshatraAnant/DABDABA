// Copyright DABDABA. All rights reserved.

#include "Animation/AnimNode_DabdabaProceduralLayer.h"

#include "Animation/AnimInstanceProxy.h"
#include "AnimationRuntime.h"
#include "Rules/AnimRules.h"

namespace
{
	/** Axes of the actor, expressed in component space. */
	struct FAxes
	{
		FVector Forward = FVector::ForwardVector;
		FVector Right = FVector::RightVector;
		FVector Up = FVector::UpVector;
	};

	/** Forward tilt (positive leans forward), roll (positive leans right) and yaw (positive turns right). */
	FQuat Turn(const FAxes& A, float ForwardTiltDeg, float RollDeg, float YawDeg)
	{
		return FQuat(A.Up, FMath::DegreesToRadians(YawDeg)) * FQuat(A.Right, FMath::DegreesToRadians(ForwardTiltDeg)) * FQuat(A.Forward, FMath::DegreesToRadians(-RollDeg));
	}

	/** Where a bone ends up when one of its ancestors moved from OldParent to NewParent and its own local pose did not change. */
	FTransform Follow(const FTransform& OldChild, const FTransform& OldParent, const FTransform& NewParent)
	{
		return OldChild * OldParent.Inverse() * NewParent;
	}

	FTransform Rotated(const FTransform& Bone, const FQuat& Delta)
	{
		FTransform Out = Bone;
		Out.SetRotation((Delta * Bone.GetRotation()).GetNormalized());
		return Out;
	}

	/** Turns a bone so that the direction to its child goes from OldDir to NewDir. */
	FTransform Aimed(const FTransform& Bone, const FVector& OldDir, const FVector& NewDir)
	{
		return Rotated(Bone, FQuat::FindBetweenNormals(OldDir.GetSafeNormal(), NewDir.GetSafeNormal()));
	}

	dabdaba::rules::anim::FV3 V3(const FVector& V) { return {V.X, V.Y, V.Z}; }
	FVector Vec(const dabdaba::rules::anim::FV3& V) { return FVector(V.X, V.Y, V.Z); }
}

FAnimNode_DabdabaProceduralLayer::FAnimNode_DabdabaProceduralLayer()
{
	// UE5 and MetaHuman body skeleton names (data/tables/animations.json, settings.bone_*).
	Pelvis.BoneName = TEXT("pelvis");
	Spine.BoneName = TEXT("spine_03");
	Chest.BoneName = TEXT("spine_05");
	Neck.BoneName = TEXT("neck_01");
	Head.BoneName = TEXT("head");
	ThighL.BoneName = TEXT("thigh_l");
	CalfL.BoneName = TEXT("calf_l");
	FootL.BoneName = TEXT("foot_l");
	ThighR.BoneName = TEXT("thigh_r");
	CalfR.BoneName = TEXT("calf_r");
	FootR.BoneName = TEXT("foot_r");
}

void FAnimNode_DabdabaProceduralLayer::InitializeBoneReferences(const FBoneContainer& RequiredBones)
{
	for (FBoneReference* Bone : {&Pelvis, &Spine, &Chest, &Neck, &Head, &ThighL, &CalfL, &FootL, &ThighR, &CalfR, &FootR})
	{
		Bone->Initialize(RequiredBones);
	}
}

bool FAnimNode_DabdabaProceduralLayer::IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones)
{
	return Pelvis.IsValidToEvaluate(RequiredBones) && Spine.IsValidToEvaluate(RequiredBones) && Chest.IsValidToEvaluate(RequiredBones)
		&& Neck.IsValidToEvaluate(RequiredBones) && Head.IsValidToEvaluate(RequiredBones);
}

void FAnimNode_DabdabaProceduralLayer::UpdateInternal(const FAnimationUpdateContext& Context)
{
	FAnimNode_SkeletalControlBase::UpdateInternal(Context);
	Seconds += Context.GetDeltaTime();
	if (Seconds > 3600.f)
	{
		Seconds = FMath::Fmod(Seconds, 3600.f);
	}
}

void FAnimNode_DabdabaProceduralLayer::EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms)
{
	const FBoneContainer& Bones = Output.Pose.GetPose().GetBoneContainer();
	const FTransform Component = Output.AnimInstanceProxy->GetComponentTransform();
	const FTransform Actor = Output.AnimInstanceProxy->GetActorTransform();
	FAxes A;
	A.Forward = Component.InverseTransformVectorNoScale(Actor.GetUnitAxis(EAxis::X));
	A.Right = Component.InverseTransformVectorNoScale(Actor.GetUnitAxis(EAxis::Y));
	A.Up = Component.InverseTransformVectorNoScale(Actor.GetUnitAxis(EAxis::Z));

	const FDabdabaProceduralPose& P = Pose;
	const float Shake = P.Shiver * ShiverDeg * FMath::Sin(Seconds * 2.f * PI * ShiverHz);
	const float Shake2 = P.Shiver * ShiverDeg * FMath::Sin(Seconds * 2.f * PI * ShiverHz * 1.31f + 1.f);

	auto Get = [&](const FBoneReference& B) { return Output.Pose.GetComponentSpaceTransform(B.GetCompactPoseIndex(Bones)); };
	auto Emit = [&](const FBoneReference& B, const FTransform& T) { OutBoneTransforms.Add(FBoneTransform(B.GetCompactPoseIndex(Bones), T)); };

	// Pelvis: drops for the lower foot.
	const FTransform OldPelvis = Get(Pelvis);
	FTransform NewPelvis = OldPelvis;
	if (P.bFootIK)
	{
		NewPelvis.AddToTranslation(A.Up * P.PelvisOffsetZ);
	}
	Emit(Pelvis, NewPelvis);

	// Spine and chest share the lean, hits, rider lean and cabin sway; the chest also breathes.
	const float BodyTilt = P.LeanPitchDeg + (P.bHits ? P.HitPitchDeg : 0.f) + P.CabinPitchDeg + (P.bBody ? P.Slump * SlumpDeg * 0.3f : 0.f);
	const float BodyRoll = P.LeanRollDeg + (P.bHits ? P.HitRollDeg : 0.f) + P.RiderLeanDeg + P.CabinRollDeg;
	const float BodyYaw = (P.bHits ? P.HitYawDeg : 0.f);
	const float Look = P.bLookAt ? 1.f : 0.f;

	const FTransform OldSpine = Get(Spine);
	const FTransform NewSpine = Rotated(Follow(OldSpine, OldPelvis, NewPelvis), Turn(A, BodyTilt * 0.5f, BodyRoll * 0.5f, BodyYaw * 0.5f + P.SpineYawDeg * Look));
	Emit(Spine, NewSpine);

	const FTransform OldChest = Get(Chest);
	const float Breath = P.bBody ? -P.Breath * BreathDeg : 0.f;
	const FTransform NewChest = Rotated(Follow(OldChest, OldSpine, NewSpine), Turn(A, BodyTilt * 0.5f + Breath, BodyRoll * 0.5f + Shake * 0.5f, BodyYaw * 0.5f));
	Emit(Chest, NewChest);

	const FTransform OldNeck = Get(Neck);
	const FTransform NewNeck = Rotated(Follow(OldNeck, OldChest, NewChest), Turn(A, (P.bBody ? P.Slump * SlumpDeg * 0.4f : 0.f), 0.f, P.NeckYawDeg * Look));
	Emit(Neck, NewNeck);

	const FTransform OldHead = Get(Head);
	// The head keeps more level than the body in a vehicle, like a real passenger.
	const FTransform NewHead = Rotated(Follow(OldHead, OldNeck, NewNeck),
		Turn(A, -P.HeadPitchDeg * Look + (P.bBody ? P.Slump * SlumpDeg * 0.3f : 0.f) + Shake2, -P.CabinRollDeg * 0.5f, P.HeadYawDeg * Look));
	Emit(Head, NewHead);

	// Legs: follow the pelvis, then two-bone IK puts each foot on the ground and lays it flat.
	if (P.bFootIK && P.FootAlpha > 0.f && ThighL.IsValidToEvaluate(Bones) && CalfL.IsValidToEvaluate(Bones) && FootL.IsValidToEvaluate(Bones)
		&& ThighR.IsValidToEvaluate(Bones) && CalfR.IsValidToEvaluate(Bones) && FootR.IsValidToEvaluate(Bones))
	{
		auto Leg = [&](const FBoneReference& ThighRef, const FBoneReference& CalfRef, const FBoneReference& FootRef, float OffsetZ, float PitchDeg, float RollDeg)
		{
			const FTransform OldThigh = Get(ThighRef);
			const FTransform OldCalf = Get(CalfRef);
			const FTransform OldFoot = Get(FootRef);
			const FTransform Thigh = Follow(OldThigh, OldPelvis, NewPelvis);
			const FTransform Calf = Follow(OldCalf, OldPelvis, NewPelvis);
			const FTransform Foot = Follow(OldFoot, OldPelvis, NewPelvis);
			// The foot target is where the animation put it, plus the ground offset (not dragged down by the pelvis).
			const FVector Target = OldFoot.GetLocation() + A.Up * OffsetZ;
			const FVector Mid = (Thigh.GetLocation() + Foot.GetLocation()) * 0.5f;
			const FVector Pole = Calf.GetLocation() + (Calf.GetLocation() - Mid) * 2.f;
			const dabdaba::rules::anim::FTwoBoneResult R =
				dabdaba::rules::anim::SolveTwoBoneIK(V3(Thigh.GetLocation()), V3(Calf.GetLocation()), V3(Foot.GetLocation()), V3(Target), V3(Pole));
			const FVector NewKnee = Vec(R.Mid);
			const FVector NewAnkle = Vec(R.End);

			const FTransform NewThigh = Aimed(Thigh, Calf.GetLocation() - Thigh.GetLocation(), NewKnee - Thigh.GetLocation());
			FTransform CalfAfterThigh = Follow(Calf, Thigh, NewThigh);
			const FTransform FootAfterThigh = Follow(Foot, Thigh, NewThigh);
			FTransform NewCalf = Aimed(CalfAfterThigh, FootAfterThigh.GetLocation() - CalfAfterThigh.GetLocation(), NewAnkle - CalfAfterThigh.GetLocation());
			NewCalf.SetLocation(NewKnee);
			FTransform NewFoot = Follow(FootAfterThigh, CalfAfterThigh, NewCalf);
			NewFoot.SetLocation(NewAnkle);
			// Lie flat on the slope, from the rotation the clip gave the foot.
			NewFoot.SetRotation((Turn(A, -PitchDeg, RollDeg, 0.f) * OldFoot.GetRotation()).GetNormalized());

			Emit(ThighRef, NewThigh);
			Emit(CalfRef, NewCalf);
			Emit(FootRef, NewFoot);
		};
		Leg(ThighL, CalfL, FootL, P.LeftFootOffsetZ, P.LeftFootPitchDeg * P.FootAlpha, P.LeftFootRollDeg * P.FootAlpha);
		Leg(ThighR, CalfR, FootR, P.RightFootOffsetZ, P.RightFootPitchDeg * P.FootAlpha, P.RightFootRollDeg * P.FootAlpha);
	}

	OutBoneTransforms.Sort(FCompareBoneTransformIndex());
}

void FAnimNode_DabdabaProceduralLayer::GatherDebugData(FNodeDebugData& DebugData)
{
	FString Line = DebugData.GetNodeName(this);
	Line += FString::Printf(TEXT("(lean %.1f/%.1f, pelvis %.1f, look %.0f, breath %.2f, hit %.1f)"), Pose.LeanRollDeg, Pose.LeanPitchDeg, Pose.PelvisOffsetZ,
		Pose.HeadYawDeg + Pose.NeckYawDeg + Pose.SpineYawDeg, Pose.Breath, Pose.HitPitchDeg);
	DebugData.AddDebugItem(Line);
	ComponentPose.GatherDebugData(DebugData);
}
