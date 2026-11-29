#include "AnimGraphNode_TerFootLock.h"

#define LOCTEXT_NAMESPACE "TerFootLock"

FText UAnimGraphNode_TerFootLock::GetControllerDescription() const
{
	return LOCTEXT("FootLock", "Ter Foot Lock");
}

FText UAnimGraphNode_TerFootLock::GetTooltipText() const
{
	return LOCTEXT("FootLockTooltip", "Pins planted feet in world space and eases them back to the animation when lifted.");
}

FText UAnimGraphNode_TerFootLock::GetNodeTitle(ENodeTitleType::Type TitleType) const
{
	return GetControllerDescription();
}

#undef LOCTEXT_NAMESPACE
