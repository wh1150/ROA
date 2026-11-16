#pragma once

#include "FieldNotificationId.h"
#include "UI/TerUIUserWidget.h"
#include "TerObjectivePanelWidget.generated.h"

class UDynamicEntryBox;
class UTerObjectiveEntryWidget;
class UTerObjectiveViewModel;

UCLASS(Blueprintable)
class TERGAME_API UTerObjectivePanelWidget : public UTerUIUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UDynamicEntryBox> ObjectiveEntries;

private:
	void HandleEntriesChanged(UObject* ViewModel, UE::FieldNotification::FFieldId FieldId);
	void RefreshEntries();

	UPROPERTY(Transient)
	TObjectPtr<UTerObjectiveViewModel> ObjectiveViewModel;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UTerObjectiveEntryWidget>> EntryWidgets;
};
