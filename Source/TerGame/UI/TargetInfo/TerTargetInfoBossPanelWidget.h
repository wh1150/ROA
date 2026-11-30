#pragma once

#include "CoreMinimal.h"
#include "UI/TerUIUserWidget.h"
#include "TerTargetInfoBossPanelWidget.generated.h"

class UTextBlock;
class UTerTargetInfoGaugeWidget;
class UTerTargetInfoViewModel;

// --- 화면 중앙 상단에 고정되는 보스 이름·HP 패널. 보스 조우부터 사망까지 락온과 무관하게 표시한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerTargetInfoBossPanelWidget : public UTerUIUserWidget
{
    GENERATED_BODY()

public:
    // --- nullptr이면 표시 값을 비운다.
    void SetBoss(UTerTargetInfoViewModel* Boss);
    // --- 같은 보스의 HP·이름 변경을 반영한다.
    void RefreshBoss();
    void SetHealthWidthRange(FVector2D WidthRange);

protected:
    UPROPERTY(BlueprintReadOnly, meta = (BindWidget), Category = "Target Info|Boss")
    TObjectPtr<UTextBlock> BossName;

    UPROPERTY(BlueprintReadOnly, meta = (BindWidget), Category = "Target Info|Boss")
    TObjectPtr<UTerTargetInfoGaugeWidget> BossHealthGauge;

private:
    UPROPERTY(Transient)
    TObjectPtr<UTerTargetInfoViewModel> BossViewModel;
};
