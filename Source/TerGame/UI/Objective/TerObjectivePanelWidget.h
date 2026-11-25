#pragma once

#include "FieldNotificationId.h"
#include "UI/TerUIUserWidget.h"
#include "TerObjectivePanelWidget.generated.h"

class UDynamicEntryBox;
class UTerObjectiveEntryWidget;
class UTerObjectiveViewModel;
class UWidgetAnimation;

UCLASS(Blueprintable)
class TERGAME_API UTerObjectivePanelWidget : public UTerUIUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UDynamicEntryBox> ObjectiveEntries;

	/**
	 * Optional WBP animation that folds the whole panel away when its last objective leaves.
	 * Played in reverse when the panel shows objectives again.
	 */
	UPROPERTY(Transient, meta=(BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> PanelDisappear;

private:
	void HandleEntriesChanged(UObject* ViewModel, UE::FieldNotification::FFieldId FieldId);
	void RefreshEntries();
	void HandleEntryLeft(UTerObjectiveEntryWidget* Widget);
	void UpdatePanelVisibility();
	void FoldPanel();
	void UnfoldPanel();

	UFUNCTION()
	void HandlePanelAnimationFinished();

	bool bPanelFoldBound = false;
	/** Folding away (playing PanelDisappear forward). */
	bool bPanelFolding = false;
	/** PanelDisappear finished forward; the panel keeps its folded look until unfolded. */
	bool bPanelFolded = false;

	UPROPERTY(Transient)
	TObjectPtr<UTerObjectiveViewModel> ObjectiveViewModel;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UTerObjectiveEntryWidget>> EntryWidgets;

	/** Lines playing their leave presentation; removed from the entry box when it ends. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTerObjectiveEntryWidget>> LeavingWidgets;
};
