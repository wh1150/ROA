#include "Camera/ScreenEffect/TerScreenEffectSpecialized.h"

#include "Camera/ScreenEffect/TerScreenEffectChannel_DashScreen.h"
#include "Camera/ScreenEffect/TerScreenEffectChannel_DodgeWorldScanBridge.h"

UTerScreenEffectDashScreen::UTerScreenEffectDashScreen()
{
	bChannelDefinesDuration = true;
	StopBlendTime = 0.0f;
}

ETerScreenEffectLength UTerScreenEffectDashScreen::GetLengthMode() const
{
	return ETerScreenEffectLength::Fixed;
}

float UTerScreenEffectDashScreen::ResolveDuration(float RequestDuration) const
{
	return FMath::Max(Profile.Blur.Duration, Profile.Chromatic.Duration);
}

TSubclassOf<UTerScreenEffectChannel> UTerScreenEffectDashScreen::GetChannelClass() const
{
	return UTerScreenEffectChannel_DashScreen::StaticClass();
}

void UTerScreenEffectDashScreen::GetCurves(TArray<const UCurveFloat*>& OutCurves) const
{
	OutCurves.Add(Profile.Blur.Curve);
	OutCurves.Add(Profile.Chromatic.Curve);
}

UTerScreenEffectDodgeWorldScan::UTerScreenEffectDodgeWorldScan()
{
	FixedDuration = 1.05f;
	StopBlendTime = 0.0f;
}

TSubclassOf<UTerScreenEffectChannel> UTerScreenEffectDodgeWorldScan::GetChannelClass() const
{
	return UTerScreenEffectChannel_DodgeWorldScanBridge::StaticClass();
}

void UTerScreenEffectDodgeWorldScan::GetCurves(TArray<const UCurveFloat*>& OutCurves) const
{
	OutCurves.Add(Settings.ExpandCurve);
	OutCurves.Add(Settings.FadeOutCurve);
}
