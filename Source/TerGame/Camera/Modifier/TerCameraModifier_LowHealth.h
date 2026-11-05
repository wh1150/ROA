#pragma once

#include "Camera/CameraModifier.h"
#include "TerCameraModifier_LowHealth.generated.h"

// --- 최종 월드 화면의 채도만 담당한다. 경고 위젯이 생성/해제하며 HUD 색상에는 관여하지 않는다.
UCLASS()
class TERGAME_API UTerCameraModifier_LowHealth : public UCameraModifier
{
	GENERATED_BODY()

public:
	void SetDesaturation(float Amount);
	virtual bool ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV) override;

private:
	FPostProcessSettings Settings;
	float Desaturation = -1.0f;
};
