#pragma once

#include "CoreMinimal.h"
#include "FieldNotificationId.h"
#include "UI/TerUIUserWidget.h"
#include "TerObjectivePanelWidget.generated.h"

class UDynamicEntryBox;
class UTerObjectiveViewModel;

/**
 * HUD Extension으로 상주하는 진행도 패널. UTerObjectiveViewModel의 진행도 목록을 그대로 표시한다.
 * 완료된 진행도도 요청 쪽이 숨길 때까지 남긴다. 표시 중인 목표가 모두 완료되면 서버가 유지 + 페이드 시간 뒤에 숨긴다(D127).
 * 항목 위젯 클래스는 ObjectiveEntries의 Entry Widget Class로 정한다.
 */
UCLASS(Blueprintable)
class TERGAME_API UTerObjectivePanelWidget : public UTerUIUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	// --- 모든 목표가 완료되어 페이드가 시작될 때 한 번. HoldSeconds 뒤 FadeSeconds 동안 사라지는 애니메이션을 BP에서 재생한다.
	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Objective")
	void OnObjectivesFadeOutStarted(float HoldSeconds, float FadeSeconds);

	// --- 페이드 상태가 끝날 때(목표가 숨겨졌거나 새 목표가 생김) 한 번. BP는 투명도를 원래대로 돌린다.
	UFUNCTION(BlueprintImplementableEvent, Category="Ter|Objective")
	void OnObjectivesFadeOutReset();

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UDynamicEntryBox> ObjectiveEntries;

private:
	void HandleObjectivesChanged(UObject* ViewModel, UE::FieldNotification::FFieldId FieldId);
	void RefreshObjectives();

	UPROPERTY(Transient)
	TObjectPtr<UTerObjectiveViewModel> ObjectiveViewModel;

	bool bFadingOut = false;
};
