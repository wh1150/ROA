#include "Camera/ScreenEffect/TerDashScreenEffect.h"

float FTerDashScreenChannel::Evaluate(const float Age, const float InitialStrength) const
{
    if (Duration <= 0.0f || Age >= Duration || Strength <= 0.0f)
    {
        return 0.0f;
    }
    const float Time = FMath::Clamp(Age / Duration, 0.0f, 1.0f);
    const float Envelope = Curve ? FMath::Clamp(Curve->GetFloatValue(Time), 0.0f, 1.0f)
        : Time < 0.15f ? FMath::SmoothStep(0.0f, 0.15f, Time)
        : 1.0f - FMath::SmoothStep(0.15f, 1.0f, Time);
    // 재생 중 저스트 회피가 성립하면 현재 세기에서 이어지고 종료는 항상 0으로 수렴한다.
    return FMath::Min(Strength, InitialStrength * (1.0f - Time) + Strength * Envelope);
}
