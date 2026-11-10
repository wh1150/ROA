#include "Camera/ScreenEffect/TerScreenEffectSpecialized.h"

#include "Materials/MaterialInterface.h"
#include "Camera/ScreenEffect/TerScreenEffectChannel_DashScreen.h"
#include "Camera/ScreenEffect/TerScreenEffectChannel_DodgeWorldScan.h"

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

float UTerScreenEffectDodgeWorldScan::ResolveDuration(float RequestDuration) const
{
	if (GetLengthMode() == ETerScreenEffectLength::Request && RequestDuration > 0.0f)
	{
		const float Fade = FMath::IsFinite(Settings.FadeOutDuration) ? FMath::Max(0.0f, Settings.FadeOutDuration) : 0.0f;
		return RequestDuration + Fade;
	}
	return Super::ResolveDuration(RequestDuration);
}

TSubclassOf<UTerScreenEffectChannel> UTerScreenEffectDodgeWorldScan::GetChannelClass() const
{
	return UTerScreenEffectChannel_DodgeWorldScan::StaticClass();
}

void UTerScreenEffectDodgeWorldScan::GetCurves(TArray<const UCurveFloat*>& OutCurves) const
{
	OutCurves.Add(Settings.ExpandCurve);
	OutCurves.Add(Settings.FadeOutCurve);
}

void UTerScreenEffectDashScreen::GetMaterials(TArray<UMaterialInterface*>& OutMaterials) const
{
	if (Material)
	{
		OutMaterials.AddUnique(Material);
	}
}

void UTerScreenEffectDodgeWorldScan::GetMaterials(TArray<UMaterialInterface*>& OutMaterials) const
{
	if (Settings.Material)
	{
		OutMaterials.AddUnique(Settings.Material);
	}
}
