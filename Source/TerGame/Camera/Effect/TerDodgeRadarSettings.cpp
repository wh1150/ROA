#include "Camera/Effect/TerDodgeRadarSettings.h"

#include "Curves/CurveFloat.h"
#include "UI/Foundation/TerUIEffectLibrary.h"

float FTerDodgeRadarSettings::GetRevealEnd() const
{
    return FMath::Max(0.0f, RevealDuration) + 2.0f * FMath::Max(0.0f, RingInterval);
}

float FTerDodgeRadarSettings::GetEndTime() const
{
    return GetRevealEnd() + FMath::Max(0.0f, HoldDuration) + FMath::Max(0.0f, BlinkDuration);
}

FVector FTerDodgeRadarSettings::GetRingProgress(const float Age) const
{
    FVector Progress;
    for (int32 Index = 0; Index < 3; ++Index)
    {
        const float LocalAge = Age - Index * FMath::Max(0.0f, RingInterval);
        const float Time = RevealDuration > 0.0f ? LocalAge / RevealDuration : 1.0f;
        Progress[Index] = LocalAge < 0.0f ? 0.0f : Time >= 1.0f ? 1.0f
            : RevealCurve ? FMath::Clamp(RevealCurve->GetFloatValue(Time), 0.0f, 1.0f)
            : FMath::SmoothStep(0.0f, 1.0f, Time);
    }
    return Progress;
}

float FTerDodgeRadarSettings::GetOpacity(const float Age) const
{
    if (Age >= GetEndTime())
    {
        return 0.0f;
    }
    const float BlinkStart = GetRevealEnd() + FMath::Max(0.0f, HoldDuration);
    // 종료 조건과 별도로 분모도 보호해 0초 설정의 인라인 컴파일 경고를 방지한다.
    const float SafeBlinkDuration = FMath::Max(BlinkDuration, UE_SMALL_NUMBER);
    return Age < BlinkStart ? 1.0f
        : UTerUIEffectLibrary::GetToggleBlink((Age - BlinkStart) / SafeBlinkDuration, BlinkCount);
}
