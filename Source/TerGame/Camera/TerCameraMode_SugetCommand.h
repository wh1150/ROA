#pragma once

#include "Camera/Mode/TerCameraMode.h"
#include "TerCameraMode_SugetCommand.generated.h"

/** Tracks the frozen world aim while the companion ping click is held. */
UCLASS()
class TERGAME_API UTerCameraMode_SugetCommand : public UTerCameraMode
{
	GENERATED_BODY()

public:
	UTerCameraMode_SugetCommand();
	virtual void OnActivation() override;
	virtual float GetBlendOutTimeOverride() const override { return GetBlendTime(); }

protected:
	virtual FVector GetPivotLocation() const override;
	virtual void UpdateView(float DeltaTime) override;

private:
	int32 CapturedRequestId = INDEX_NONE;
	FVector CameraOffsetFromPivot = FVector::ZeroVector;
	FVector AimLocation = FVector::ZeroVector;
	double SourceAimYaw = 0.0;
};
