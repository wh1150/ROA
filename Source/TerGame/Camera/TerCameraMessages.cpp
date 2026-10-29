#include "Camera/TerCameraMessages.h"
#include "Curves/CurveFloat.h"

float FTerCameraScreenNoiseSettings::EvaluateStrength(float Age) const
{
	if (!FMath::IsFinite(Duration) || Duration <= 0.0f || Age >= Duration) return 0.0f;
	const float Time = FMath::Clamp(Age / Duration, 0.0f, 1.0f);
	float Progress = Time;
	if (Curve && Time > 0.0f && Time < 1.0f)
	{
		const float Value = Curve->GetFloatValue(Time);
		if (FMath::IsFinite(Value)) Progress = FMath::Clamp(Value, 0.0f, 1.0f);
	}
	const float Value = FMath::Lerp(StartStrength, EndStrength, Progress);
	return FMath::IsFinite(Value) ? FMath::Max(0.0f, Value) : 0.0f;
}
