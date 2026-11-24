#pragma once
#include "AnimGraphNode_Base.h"
#include "Player/Animation/TerAnimNode_MuleRider.h"
#include "AnimGraphNode_TerMuleRider.generated.h"

UCLASS()
class TERANIMATIONGRAPH_API UAnimGraphNode_TerMuleRider : public UAnimGraphNode_Base
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, Category="Settings") FTerAnimNode_MuleRider Node;
	virtual FText GetNodeTitle(ENodeTitleType::Type TitleType) const override { return NSLOCTEXT("Ter", "MuleRider", "MULE Rider Inertia and Contacts"); }
	virtual FText GetTooltipText() const override { return NSLOCTEXT("Ter", "MuleRiderTip", "Pelvis, chest and head respond in sequence to carrier motion while the support hand and feet stay planted."); }
	virtual FString GetNodeCategory() const override { return TEXT("Ter|Execution"); }
};
