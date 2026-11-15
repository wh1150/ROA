#pragma once

#include "FieldNotificationId.h"
#include "UI/TerUIUserWidget.h"
#include "TerObjectivePanelWidget.generated.h"

class UDynamicEntryBox;
class UTerObjectiveViewModel;
class UTerObjectiveEntryWidget;

/** Persistent panel. Layer and session are data; Blueprint owns layout and group presentation. */
UCLASS(Blueprintable)
class TERGAME_API UTerObjectivePanelWidget : public UTerUIUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UDynamicEntryBox> ObjectiveEntries;

	UPROPERTY(Transient, BlueprintReadOnly, Category="Ter|Objective")
	TObjectPtr<UTerObjectiveViewModel> ObjectiveViewModel;

private:
	void HandleObjectivesChanged(UObject* ViewModel, UE::FieldNotification::FFieldId FieldId);
	void RefreshObjectives();

	UPROPERTY(Transient)
	TMap<FGuid, TObjectPtr<UTerObjectiveEntryWidget>> Entries;
};
