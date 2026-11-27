#include "AnimGraphNode_TerMalfunctionTwitch.h"

#define LOCTEXT_NAMESPACE "TerMalfunctionTwitch"

FText UAnimGraphNode_TerMalfunctionTwitch::GetNodeTitle(ENodeTitleType::Type TitleType) const
{
	return LOCTEXT("Title", "Ter Malfunction Twitch");
}

FText UAnimGraphNode_TerMalfunctionTwitch::GetTooltipText() const
{
	return LOCTEXT("Tooltip", "Shakes damaged parts reported by the owner's Armor VFX component. Place after the montage slots.");
}

FString UAnimGraphNode_TerMalfunctionTwitch::GetNodeCategory() const
{
	return TEXT("Ter");
}

#undef LOCTEXT_NAMESPACE
