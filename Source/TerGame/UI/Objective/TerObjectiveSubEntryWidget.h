#pragma once

#include "Player/TerPopupObjectiveMessages.h"
#include "UI/TerUIUserWidget.h"
#include "TerObjectiveSubEntryWidget.generated.h"

class UCommonTextBlock;

UCLASS(Blueprintable)
class TERGAME_API UTerObjectiveSubEntryWidget : public UTerUIUserWidget
{
	GENERATED_BODY()

public:
	void SetSubObjective(const FTerObjectiveSubSnapshot& SubObjective);

protected:
	UPROPERTY(BlueprintReadOnly, Category="Ter|Objective")
	FTerObjectiveSubSnapshot Snapshot;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidget))
	TObjectPtr<UCommonTextBlock> TitleText;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidget))
	TObjectPtr<UCommonTextBlock> CountText;

	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Objective")
	void OnSatisfiedStyleChanged(bool bSatisfied);
};
