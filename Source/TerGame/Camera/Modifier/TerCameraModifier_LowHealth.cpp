#include "Camera/Modifier/TerCameraModifier_LowHealth.h"

#include "Camera/PlayerCameraManager.h"

void UTerCameraModifier_LowHealth::SetDesaturation(float Amount)
{
	Amount = FMath::Clamp(Amount, 0.0f, 1.0f);
	if (Desaturation == Amount)
	{
		return;
	}
	Desaturation = Amount;
	Settings.bOverride_ColorSaturation = true;
	Settings.ColorSaturation = FVector4(1.0f - Amount, 1.0f - Amount, 1.0f - Amount, 1.0f);
}

bool UTerCameraModifier_LowHealth::ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV)
{
	if (CameraOwner && Desaturation > 0.0f)
	{
		CameraOwner->AddCachedPPBlend(Settings, 1.0f);
	}
	return false;
}
