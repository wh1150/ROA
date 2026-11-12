#pragma once

#include "CoreMinimal.h"
#include "FieldNotificationId.h"
#include "UI/TerUIUserWidget.h"
#include "TerObjectivePanelWidget.generated.h"

class UDynamicEntryBox;
class UTerObjectiveViewModel;

/**
 * HUD Extension으로 상주하는 진행도 패널. UTerObjectiveViewModel의 진행도 목록을 그대로 표시한다.
 * 완료된 진행도도 요청 쪽이 숨길 때까지 남긴다. 항목 위젯 클래스는 ObjectiveEntries의 Entry Widget Class로 정한다.
 */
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
	void HandleObjectivesChanged(UObject* ViewModel, UE::FieldNotification::FFieldId FieldId);
	void RefreshObjectives();

	UPROPERTY(Transient)
	TObjectPtr<UTerObjectiveViewModel> ObjectiveViewModel;
};
