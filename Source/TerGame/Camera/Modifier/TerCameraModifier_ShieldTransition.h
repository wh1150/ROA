#pragma once

#include "Camera/CameraModifier.h"
#include "TerCameraModifier_ShieldTransition.generated.h"

class UMaterialInterface;
class UMaterialInstanceDynamic;
class UCurveFloat;

// --- 쉴드 생성·파괴의 삼각형 진행을 최종 카메라에 합성한다. 월드 시간과 일시정지를 따른다.
UCLASS()
class TERGAME_API UTerCameraModifier_ShieldTransition : public UCameraModifier
{
    GENERATED_BODY()

public:
    void Play(UMaterialInterface* Parent, bool bRestore, float Duration, float FadeOutDuration,
        UCurveFloat* Curve = nullptr);
    void FinishEffect();
    virtual bool ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV) override;

private:
    friend class FTerShieldTransitionCurveTest;

    float EvaluateProgress(float Now) const;
    void UpdateCurveProgress(float Now);

    UPROPERTY(Transient)
    TObjectPtr<UCurveFloat> ProgressCurve;

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> Material;

    FPostProcessSettings Settings;
    float StartTime = 0.0f;
    float TransitionDuration = 0.0f;
    float FadeDuration = 0.0f;
    float StartProgress = 0.0f;
    float TargetProgress = 1.0f;
    float LastCurveProgress = -1.0f;
};
