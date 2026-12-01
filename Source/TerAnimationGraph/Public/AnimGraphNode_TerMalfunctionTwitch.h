#pragma once

#include "AnimGraphNode_Base.h"
#include "VFX/TerAnimNode_MalfunctionTwitch.h"
#include "AnimGraphNode_TerMalfunctionTwitch.generated.h"

UCLASS()
class TERANIMATIONGRAPH_API UAnimGraphNode_TerMalfunctionTwitch : public UAnimGraphNode_Base
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category="Settings")
	FTerAnimNode_MalfunctionTwitch Node;

	virtual FText GetNodeTitle(ENodeTitleType::Type TitleType) const override;
	virtual FText GetTooltipText() const override;
	virtual FString GetNodeCategory() const override;
};
