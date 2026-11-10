#include "Camera/ScreenEffect/TerDodgeWorldScanSettings.h"

#include "Curves/CurveFloat.h"

float FTerDodgeWorldScanSettings::GetDuration() const
{
    return FMath::Max(0.0f, ExpandDuration) + FMath::Max(0.0f, HoldDuration)
        + FMath::Max(0.0f, FadeOutDuration);
}

float FTerDodgeWorldScanSettings::GetProgress(const float Age) const
{
    if (ExpandDuration <= 0.0f || Age >= ExpandDuration)
    {
        return 1.0f;
    }
    if (Age <= 0.0f)
    {
        return 0.0f;
    }
    const float Time = Age / FMath::Max(ExpandDuration, UE_SMALL_NUMBER);
    return ExpandCurve ? FMath::Clamp(ExpandCurve->GetFloatValue(Time), 0.0f, 1.0f)
        : FMath::SmoothStep(0.0f, 1.0f, Time);
}

float FTerDodgeWorldScanSettings::GetOpacity(const float Age) const
{
    if (Age < 0.0f || Age >= GetDuration())
    {
        return 0.0f;
    }
    const float FadeStart = FMath::Max(0.0f, ExpandDuration) + FMath::Max(0.0f, HoldDuration);
    if (Age <= FadeStart)
    {
        return 1.0f;
    }
    const float Time = (Age - FadeStart) / FMath::Max(FadeOutDuration, UE_SMALL_NUMBER);
    return FadeOutCurve ? FMath::Clamp(FadeOutCurve->GetFloatValue(Time), 0.0f, 1.0f)
        : 1.0f - FMath::SmoothStep(0.0f, 1.0f, Time);
}
