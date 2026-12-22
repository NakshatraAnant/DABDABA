// Copyright DABDABA. All rights reserved.
//
// Editor side of FAnimNode_DabdabaProceduralLayer: makes "Dabdaba Procedural Layer" available in Animation
// Blueprints (docs/manual/M16_animation.md, step 4).

#pragma once

#include "AnimGraphNode_SkeletalControlBase.h"
#include "Animation/AnimNode_DabdabaProceduralLayer.h"
#include "CoreMinimal.h"

#include "AnimGraphNode_DabdabaProceduralLayer.generated.h"

UCLASS(MinimalAPI)
class UAnimGraphNode_DabdabaProceduralLayer : public UAnimGraphNode_SkeletalControlBase
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Settings")
	FAnimNode_DabdabaProceduralLayer Node;

	virtual FText GetNodeTitle(ENodeTitleType::Type TitleType) const override;
	virtual FText GetTooltipText() const override;

protected:
	virtual FText GetControllerDescription() const override;
	virtual const FAnimNode_SkeletalControlBase* GetNode() const override { return &Node; }
};
