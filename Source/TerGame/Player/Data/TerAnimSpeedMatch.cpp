#include "Player/Data/TerAnimSpeedMatch.h"

FTerAnimSpeedMatch::FTerAnimSpeedMatch(float InSpeedRatio, float InStrideScale, float InMaxPlayRateMultiplier)
{
	SpeedRatio = FMath::Max(InSpeedRatio, UE_KINDA_SMALL_NUMBER);
	StrideScale = FMath::Max(InStrideScale, UE_KINDA_SMALL_NUMBER);
	QuerySpeedMultiplier = 1.0f / SpeedRatio;
	PlayRateMultiplier = SpeedRatio / StrideScale;
	if (InMaxPlayRateMultiplier > 0.0f)
	{
		PlayRateMultiplier = FMath::Min(PlayRateMultiplier, InMaxPlayRateMultiplier);
	}
}
