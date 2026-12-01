#pragma once

#include "AnimGraphNode_SkeletalControlBase.h"
#include "Boss/Animation/TerAnimNode_FootLock.h"
#include "AnimGraphNode_TerFootLock.generated.h"

UCLASS()
class TERANIMATIONGRAPH_API UAnimGraphNode_TerFootLock : public UAnimGraphNode_SkeletalControlBase
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category="Settings")
	FTerAnimNode_FootLock Node;

	virtual FText GetNodeTitle(ENodeTitleType::Type TitleType) const override;
	virtual FText GetTooltipText() const override;

protected:
	virtual FText GetControllerDescription() const override;
	virtual const FAnimNode_SkeletalControlBase* GetNode() const override { return &Node; }
};
