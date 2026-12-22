// Copyright DABDABA. All rights reserved.

#include "AnimGraphNode_DabdabaProceduralLayer.h"

#define LOCTEXT_NAMESPACE "DabdabaProceduralLayer"

FText UAnimGraphNode_DabdabaProceduralLayer::GetControllerDescription() const
{
	return LOCTEXT("Description", "Dabdaba Procedural Layer");
}

FText UAnimGraphNode_DabdabaProceduralLayer::GetNodeTitle(ENodeTitleType::Type TitleType) const
{
	return GetControllerDescription();
}

FText UAnimGraphNode_DabdabaProceduralLayer::GetTooltipText() const
{
	return LOCTEXT("Tooltip", "Feet on kerbs and slopes, lean, look-at, breathing, shivering, hit flinches, rider lean and cabin sway. Wire the anim instance's Procedural pose into it.");
}

#undef LOCTEXT_NAMESPACE
