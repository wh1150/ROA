#include "UI/TargetInfo/TerTargetInfoGaugeWidget.h"

#include "Components/Border.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "UI/Foundation/TerGlitchBreakBox.h"

void UTerTargetInfoGaugeWidget::NativePreConstruct()
{
    Super::NativePreConstruct();
    if (GaugeSize)
    {
        GaugeSize->SetHeightOverride(BarHeight);
        if (!bScaleWidthWithMaximum && !ActiveWidthRange.IsSet()) GaugeSize->ClearWidthOverride();
    }
    if (GaugeBackground) GaugeBackground->SetPadding(BackgroundPadding);
    if (GaugeBar) GaugeBar->SetFillColorAndOpacity(FillColor);
}

void UTerTargetInfoGaugeWidget::SetGaugePercent(float Percent, bool bAllowBreak)
{
    UTerGlitchBreakBox::SetProgressBarPercent(GaugeBar, FMath::Clamp(Percent, 0.0f, 1.0f), bAllowBreak);
}

void UTerTargetInfoGaugeWidget::SetGaugeMaximum(float Maximum)
{
    GaugeMaximum = Maximum;
    if (!GaugeSize || (!ActiveWidthRange.IsSet() && !bScaleWidthWithMaximum)) return;

    const FVector2D& Range = ActiveWidthRange.IsSet() ? ActiveWidthRange.GetValue() : WidthRange;
    const float Width = static_cast<float>(FMath::GetMappedRangeValueClamped(CapacityRange, Range, double(Maximum)));
    if (!LastAppliedWidth.IsSet() || LastAppliedWidth.GetValue() != Width)
    {
        GaugeSize->SetWidthOverride(Width);
        LastAppliedWidth = Width;
    }
}

void UTerTargetInfoGaugeWidget::SetGaugeWidthRange(FVector2D Range)
{
    if (ActiveWidthRange.IsSet() && ActiveWidthRange.GetValue() == Range) return;
    ActiveWidthRange = Range;
    SetGaugeMaximum(GaugeMaximum);
}
