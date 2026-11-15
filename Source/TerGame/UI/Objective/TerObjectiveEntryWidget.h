#pragma once

#include "Player/TerPopupObjectiveMessages.h"
#include "UI/TerUIUserWidget.h"
#include "TerObjectiveEntryWidget.generated.h"

class UCommonTextBlock;
class UDynamicEntryBox;

/** One objective with nested sub-objectives. Blueprint reads Layer to choose its presentation. */
UCLASS(Blueprintable)
class TERGAME_API UTerObjectiveEntryWidget : public UTerUIUserWidget
{
	GENERATED_BODY()

public:
	void SetObjective(const FTerObjectiveChangedMessage& Objective);

protected:
	UPROPERTY(BlueprintReadOnly, Category="Ter|Objective")
	FTerObjectiveChangedMessage Snapshot;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidget))
	TObjectPtr<UCommonTextBlock> TitleText;

	UPROPERTY(BlueprintReadOnly, meta=(BindWidget))
	TObjectPtr<UDynamicEntryBox> SubObjectiveEntries;

	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Objective")
	void OnObjectiveUpdated(const FTerObjectiveChangedMessage& Objective);

	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Objective")
	void OnCompletedStyleChanged(bool bCompleted);

	/** Fade each member of the completed group; never fade another session or the whole HUD. */
	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Objective")
	void OnObjectiveFadeOutStarted(float RemainingHoldSeconds, float RemainingFadeSeconds);

private:
	bool bFadingOut = false;
};
