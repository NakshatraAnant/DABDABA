// Copyright DABDABA. All rights reserved.

#include "Look/DabdabaSharedAnimation.h"

#include "AnimationSharingManager.h"
#include "AnimationSharingSetup.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Look/DabdabaLookSubsystem.h"
#include "World/DabdabaCrowdPedestrian.h"
#include "World/DabdabaTrafficTypes.h"

namespace DabdabaSharedAnimationPrivate
{
	/** Pedestrians that are in the shared animation now. */
	TSet<TWeakObjectPtr<const AActor>> Joined;
}

EDabdabaSharedPose UDabdabaSharedPoseProcessor::PoseFor(float SpeedCms)
{
	return SpeedCms < 10.f ? EDabdabaSharedPose::Idle : (SpeedCms < 180.f ? EDabdabaSharedPose::Walk : EDabdabaSharedPose::Hurry);
}

void UDabdabaSharedPoseProcessor::ProcessActorState_Implementation(int32& OutState, AActor* InActor, uint8 CurrentState, uint8 OnDemandState, bool& bShouldProcess)
{
	const ADabdabaCrowdPedestrian* Pedestrian = Cast<ADabdabaCrowdPedestrian>(InActor);
	bShouldProcess = Pedestrian != nullptr;
	OutState = static_cast<int32>(PoseFor(Pedestrian ? Pedestrian->GetWalkSpeed() : 0.f));
}

UEnum* UDabdabaSharedPoseProcessor::GetAnimationStateEnum_Implementation()
{
	return StaticEnum<EDabdabaSharedPose>();
}

bool FDabdabaSharedAnimation::Join(ADabdabaCrowdPedestrian& Pedestrian, USkeletalMeshComponent& Mesh)
{
	const UDabdabaLookSubsystem* Look = UDabdabaLookSubsystem::Get(&Pedestrian);
	const USkeletalMesh* Skeletal = Mesh.GetSkeletalMeshAsset();
	if (Pedestrian.GetNetMode() == NM_DedicatedServer || !Look || Look->Feature(TEXT("shared_animation")) <= 0.f || !Skeletal || !Skeletal->GetSkeleton()
		|| !UAnimationSharingManager::AnimationSharingEnabled())
	{
		return false;
	}
	UAnimationSharingManager* Manager = UAnimationSharingManager::GetAnimationSharingManager(&Pedestrian);
	if (!Manager)
	{
		const UDabdabaTrafficVisualSet* Visuals = UDabdabaTrafficVisualSet::Load();
		const UAnimationSharingSetup* Setup = Visuals ? Visuals->SharedAnimation.LoadSynchronous() : nullptr;
		Manager = Setup && UAnimationSharingManager::CreateAnimationSharingManager(&Pedestrian, Setup) ? UAnimationSharingManager::GetAnimationSharingManager(&Pedestrian) : nullptr;
	}
	if (!Manager)
	{
		return false;
	}
	if (!DabdabaSharedAnimationPrivate::Joined.Contains(&Pedestrian))
	{
		Manager->RegisterActorWithSkeletonBP(&Pedestrian, Skeletal->GetSkeleton());
		DabdabaSharedAnimationPrivate::Joined.Add(&Pedestrian);
	}
	return true;
}

void FDabdabaSharedAnimation::Leave(ADabdabaCrowdPedestrian& Pedestrian)
{
	if (DabdabaSharedAnimationPrivate::Joined.Remove(&Pedestrian) > 0)
	{
		if (UAnimationSharingManager* Manager = UAnimationSharingManager::GetAnimationSharingManager(&Pedestrian))
		{
			Manager->UnregisterActor(&Pedestrian);
		}
	}
}
