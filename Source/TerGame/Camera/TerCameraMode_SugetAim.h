#pragma once

#include "Camera/TerCameraMode_Shoulder.h"
#include "TerCameraMode_SugetAim.generated.h"

/** Close right-shoulder view for placing a companion ping. */
UCLASS(Blueprintable)
class TERGAME_API UTerCameraMode_SugetAim : public UTerCameraMode_Shoulder
{
	GENERATED_BODY()

public:
	UTerCameraMode_SugetAim();

protected:
	virtual void UpdateView(float DeltaTime) override;
};
