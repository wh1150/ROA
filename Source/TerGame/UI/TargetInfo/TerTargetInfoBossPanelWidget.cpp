#include "UI/TargetInfo/TerTargetInfoBossPanelWidget.h"

#include "Components/TextBlock.h"
#include "UI/TargetInfo/TerTargetInfoGaugeWidget.h"
#include "UI/Viewmodel/TerTargetInfoViewModel.h"

void UTerTargetInfoBossPanelWidget::SetBoss(UTerTargetInfoViewModel* Boss)
{
    const bool bNewBoss = BossViewModel != Boss;
    BossViewModel = Boss;
    // 다른 보스로 바뀌면 이전 보스의 깨짐 상태를 넘기지 않는다.
    if (bNewBoss && BossHealthGauge) BossHealthGauge->SetGaugePercent(Boss ? Boss->HealthPercent : 0.0f, false);
    RefreshBoss();
}

void UTerTargetInfoBossPanelWidget::RefreshBoss()
{
    if (BossName) BossName->SetText(BossViewModel ? BossViewModel->DisplayName : FText::GetEmpty());
    if (!BossHealthGauge) return;
    BossHealthGauge->SetGaugeMaximum(BossViewModel ? BossViewModel->MaxHealth : 0.0f);
    BossHealthGauge->SetGaugePercent(BossViewModel ? BossViewModel->HealthPercent : 0.0f);
}

void UTerTargetInfoBossPanelWidget::SetHealthWidthRange(FVector2D WidthRange)
{
    if (BossHealthGauge) BossHealthGauge->SetGaugeWidthRange(WidthRange);
}
