#include "AnimGraphNode_TerProceduralGait.h"

#define LOCTEXT_NAMESPACE "TerProceduralGait"

FText UAnimGraphNode_TerProceduralGait::GetControllerDescription() const
{
	return LOCTEXT("ProceduralGait", "Ter Procedural Gait");
}

FText UAnimGraphNode_TerProceduralGait::GetTooltipText() const
{
	return LOCTEXT("ProceduralGaitTooltip", "Keeps planted feet in world space and steps leg groups toward predicted landing spots as the body moves and turns.");
}

FText UAnimGraphNode_TerProceduralGait::GetNodeTitle(ENodeTitleType::Type TitleType) const
{
	return GetControllerDescription();
}

#undef LOCTEXT_NAMESPACE
