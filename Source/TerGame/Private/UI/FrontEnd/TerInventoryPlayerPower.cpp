#include "UI/FrontEnd/TerInventoryPlayerWidget.h"

#include "Curves/CurveFloat.h"
#include "UI/FrontEnd/TerElectronicGaugeWidget.h"
#include "UI/FrontEnd/TerStepSlider.h"
#include "UI/Viewmodel/TerEquipmentViewModel.h"

// --- 전력 표시와 미리보기 보간 -----------------------------

void UTerInventoryPlayerWidget::HandleEquipmentPowerChanged(UObject*, UE::FieldNotification::FFieldId)
{
    RefreshEquipmentPowerGauge();
}

void UTerInventoryPlayerWidget::RefreshEquipmentPowerGauge()
{
    if (UTerStepSlider* Gauge = WBP_ElectronicGauge ? WBP_ElectronicGauge->GetPowerUsageBar() : nullptr)
    {
        const float MaxPower = EquipmentViewModel ? EquipmentViewModel->MaxPower : 0.0f;
        const float UsedPower = EquipmentViewModel ? EquipmentViewModel->UsedPower : 0.0f;
        const bool bPreview = HasEquipmentPowerPreview();
        const float TargetPower = bPreview ? EquipmentViewModel->PreviewPower : UsedPower;
        Gauge->NumSteps = FMath::CeilToInt(FMath::Clamp(MaxPower / FMath::Max(PowerPerSegment, 0.01f), 1.0f, 100.0f));
        const float Ratio = MaxPower > 0.0f ? FMath::Clamp(UsedPower / MaxPower, 0.0f, 1.0f) : 0.0f;
        if (TargetPower != PowerFillTarget || !EquipmentViewModel)
        {
            PowerFillStart = PowerFillCurrent;
            PowerFillTarget = TargetPower;
            PowerFillElapsed = 0.0f;
            bPowerFillMoving = PowerFillDuration > 0.0f && !FMath::IsNearlyEqual(PowerFillCurrent, TargetPower);
            if (!bPowerFillMoving)
            {
                PowerFillCurrent = TargetPower;
            }
        }
        Gauge->SetStep(Gauge->ValueToStep(FMath::Lerp(Gauge->MinValue, Gauge->MaxValue, Ratio)));
        if (EquipmentViewModel)
        {
            // --- 동일 전력으로 돌아오는 동안에는 이전 프리뷰 색상을 유지한다.
            if (!FMath::IsNearlyEqual(TargetPower, UsedPower))
            {
                PowerPreviewColor = TargetPower > UsedPower
                    ? EquipmentViewModel->PowerIncreaseColor : EquipmentViewModel->PowerDecreaseColor;
            }
        }
        ApplyEquipmentPowerDisplay(bPreview);
    }
}

void UTerInventoryPlayerWidget::UpdateEquipmentPowerGauge(float DeltaTime)
{
    if (!bPowerFillMoving)
    {
        return;
    }
    PowerFillElapsed += FMath::Max(0.0f, DeltaTime);
    const float Progress = PowerFillDuration > 0.0f ? FMath::Min(PowerFillElapsed / PowerFillDuration, 1.0f) : 1.0f;
    const float Alpha = Progress >= 1.0f ? 1.0f : (PowerFillCurve
        ? PowerFillCurve->GetFloatValue(Progress) : FMath::InterpEaseInOut(0.0f, 1.0f, Progress, 2.0f));
    PowerFillCurrent = FMath::Max(FMath::Lerp(PowerFillStart, PowerFillTarget, Alpha), 0.0f);
    bPowerFillMoving = Progress < 1.0f;
    ApplyEquipmentPowerDisplay(HasEquipmentPowerPreview());
}

bool UTerInventoryPlayerWidget::HasEquipmentPowerPreview() const
{
    return EquipmentViewModel && EquipmentViewModel->bHasPowerPreview
        && (!FMath::IsNearlyEqual(EquipmentViewModel->PreviewPower, EquipmentViewModel->UsedPower)
            || !FMath::IsNearlyEqual(PowerFillCurrent, EquipmentViewModel->PreviewPower));
}

void UTerInventoryPlayerWidget::ApplyEquipmentPowerDisplay(bool bPreview)
{
    if (UTerStepSlider* Gauge = WBP_ElectronicGauge ? WBP_ElectronicGauge->GetPowerUsageBar() : nullptr)
    {
        const float MaxPower = EquipmentViewModel ? EquipmentViewModel->MaxPower : 0.0f;
        Gauge->SetDisplayPercent(MaxPower > 0.0f
            ? (bPreview ? EquipmentViewModel->UsedPower : PowerFillCurrent) / MaxPower : 0.0f);
        if (EquipmentViewModel)
        {
            EquipmentViewModel->SetDisplayedPower(PowerFillCurrent);
            Gauge->SetGaugePreview(bPreview && MaxPower > 0.0f ? PowerFillCurrent / MaxPower : -1.0f,
                EquipmentViewModel->GetPowerFillColor(), PowerPreviewColor,
                PowerFillTarget > MaxPower);
        }
        else
        {
            Gauge->SetGaugePreview(-1.0f, FLinearColor::White, FLinearColor::White, false);
        }
    }
}

