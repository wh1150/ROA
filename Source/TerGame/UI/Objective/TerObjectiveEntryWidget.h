#pragma once

#include "UI/TerUIUserWidget.h"
#include "UI/Viewmodel/TerObjectiveViewModel.h"
#include "TerObjectiveEntryWidget.generated.h"

class UCommonTextBlock;

UCLASS(Blueprintable)
class TERGAME_API UTerObjectiveEntryWidget : public UTerUIUserWidget
{
	GENERATED_BODY()

public:
	void SetEntry(const FTerObjectiveViewEntry& Entry, UTerObjectiveViewModel* ViewModel);

	UFUNCTION(BlueprintCallable, Category="Objective")
	void NotifyCompletionPresented();

protected:
	UFUNCTION(BlueprintImplementableEvent, Category="Objective")
	void OnEntryUpdated(const FTerObjectiveViewEntry& Entry);

	UFUNCTION(BlueprintNativeEvent, Category="Objective")
	void OnEntryCompleted();

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UCommonTextBlock> TitleText;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UCommonTextBlock> CountText;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UCommonTextBlock> DescriptionText;

private:
	TWeakObjectPtr<UTerObjectiveViewModel> ObjectiveViewModel;
	FName ObjectiveId;
	bool bCompleted = false;
};
