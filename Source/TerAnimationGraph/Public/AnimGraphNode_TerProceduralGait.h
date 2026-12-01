#pragma once

#include "AnimGraphNode_SkeletalControlBase.h"
#include "Boss/Animation/TerAnimNode_ProceduralGait.h"
#include "AnimGraphNode_TerProceduralGait.generated.h"

UCLASS()
class TERANIMATIONGRAPH_API UAnimGraphNode_TerProceduralGait : public UAnimGraphNode_SkeletalControlBase
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category="Settings")
	FTerAnimNode_ProceduralGait Node;

	virtual FText GetNodeTitle(ENodeTitleType::Type TitleType) const override;
	virtual FText GetTooltipText() const override;

protected:
	virtual FText GetControllerDescription() const override;
	virtual const FAnimNode_SkeletalControlBase* GetNode() const override { return &Node; }
};
