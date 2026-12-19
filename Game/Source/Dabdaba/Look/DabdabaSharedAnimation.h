// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "AnimationSharingTypes.h"

#include "DabdabaSharedAnimation.generated.h"

class ADabdabaCrowdPedestrian;
class USkeletalMeshComponent;

/** The poses a near crowd shares. The Animation Sharing setup lists the animations of each. */
UENUM(BlueprintType)
enum class EDabdabaSharedPose : uint8
{
	Idle,
	Walk,
	Hurry
};

/** Tells the Animation Sharing plugin which shared pose a pedestrian needs. Set it in the sharing setup asset. */
UCLASS()
class DABDABA_API UDabdabaSharedPoseProcessor : public UAnimationSharingStateProcessor
{
	GENERATED_BODY()

public:
	virtual void ProcessActorState_Implementation(int32& OutState, AActor* InActor, uint8 CurrentState, uint8 OnDemandState, bool& bShouldProcess) override;
	virtual UEnum* GetAnimationStateEnum_Implementation() override;

	static EDabdabaSharedPose PoseFor(float SpeedCms);
};

/** Puts a local pedestrian into the shared animation of the crowd and takes it out again. */
struct DABDABA_API FDabdabaSharedAnimation
{
	/** False when sharing is off for this tier or has no setup yet: then the pedestrian animates itself. */
	static bool Join(ADabdabaCrowdPedestrian& Pedestrian, USkeletalMeshComponent& Mesh);
	static void Leave(ADabdabaCrowdPedestrian& Pedestrian);
};
