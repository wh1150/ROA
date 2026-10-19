#pragma once

#include "Camera/Mode/TerCameraMode_Shoulder.h"
#include "TerCameraMode_SugetAim.generated.h"

/** Close right-shoulder view for placing a companion ping. */
UCLASS(Blueprintable)
class TERGAME_API UTerCameraMode_SugetAim : public UTerCameraMode_Shoulder
{
	GENERATED_BODY()

public:
	static constexpr float AimHeightOffset = -40.0f;
	UTerCameraMode_SugetAim();

protected:
	virtual FRotator ComputeViewRotation(const FVector& PivotLocation, float BaseArmLength, float DeltaTime) override;
};
