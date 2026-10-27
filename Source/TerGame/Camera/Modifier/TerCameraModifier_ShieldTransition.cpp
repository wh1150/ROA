#include "Camera/Modifier/TerCameraModifier_ShieldTransition.h"

#include "Camera/PlayerCameraManager.h"
#include "Curves/CurveFloat.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

void UTerCameraModifier_ShieldTransition::Play(UMaterialInterface* Parent, const bool bRestore,
    const float Duration, const float FadeOutDuration, UCurveFloat* Curve)
{
    const UWorld* World = GetWorld();
    if (!Parent || !Parent->IsPostProcessMaterial() || !World)
    {
        FinishEffect();
        return;
    }
    const float Now = World->GetTimeSeconds();
    const bool bActive = Material && Now < StartTime + TransitionDuration + FadeDuration;
    const float PreviousProgress = bActive ? EvaluateProgress(Now) : (bRestore ? 0.0f : 1.0f);
    if (!Material || Material->Parent != Parent)
    {
        Material = UMaterialInstanceDynamic::Create(Parent, this);
        Settings.WeightedBlendables.Array.Reset(1);
        Settings.WeightedBlendables.Array.Add(FWeightedBlendable(1.0f, Material));
    }
    StartTime = Now;
    StartProgress = PreviousProgress;
    TargetProgress = bRestore ? 1.0f : 0.0f;
    TransitionDuration = FMath::Max(0.001f, Duration * FMath::Abs(TargetProgress - StartProgress));
    FadeDuration = FMath::Max(0.001f, FadeOutDuration);
    ProgressCurve = Curve;
    LastCurveProgress = -1.0f;
    LastCurveUpdateTime = -1.0f;
    // 선형 진행과 페이드는 셰이더가 계산하고, 지정한 커브가 있을 때만 진행률을 갱신한다.
    Material->SetScalarParameterValue(TEXT("EffectStartTime"), StartTime);
    Material->SetScalarParameterValue(TEXT("StartProgress"), StartProgress);
    Material->SetScalarParameterValue(TEXT("TargetProgress"), TargetProgress);
    Material->SetScalarParameterValue(TEXT("TransitionDuration"), TransitionDuration);
    Material->SetScalarParameterValue(TEXT("FadeOutDuration"), FadeDuration);
    Material->SetScalarParameterValue(TEXT("ProgressOverride"), -1.0f);
    UpdateCurveProgress(Now);
}

float UTerCameraModifier_ShieldTransition::EvaluateProgress(const float Now) const
{
    const float Time = FMath::Clamp((Now - StartTime) / TransitionDuration, 0.0f, 1.0f);
    // 양 끝값은 고정해 커브 편집 오차로 시작·완료 시 진행률이 튀지 않게 한다.
    float CurveProgress = Time;
    if (ProgressCurve && Time > 0.0f && Time < 1.0f)
    {
        CurveProgress = FMath::Clamp(ProgressCurve->GetFloatValue(Time), 0.0f, 1.0f);
    }
    return FMath::Lerp(StartProgress, TargetProgress, CurveProgress);
}

void UTerCameraModifier_ShieldTransition::UpdateCurveProgress(const float Now)
{
    // 같은 월드 시간(일시정지/중복 카메라 평가)과 완료 후 페이드 구간은 재평가하지 않는다.
    if (!ProgressCurve || !Material || Now == LastCurveUpdateTime
        || LastCurveUpdateTime >= StartTime + TransitionDuration)
    {
        return;
    }
    LastCurveUpdateTime = Now;
    const float Progress = EvaluateProgress(Now);
    if (Progress != LastCurveProgress)
    {
        static const FName ProgressOverrideName(TEXT("ProgressOverride"));
        Material->SetScalarParameterValue(ProgressOverrideName, Progress);
        LastCurveProgress = Progress;
    }
}

void UTerCameraModifier_ShieldTransition::FinishEffect()
{
    Material = nullptr;
    ProgressCurve = nullptr;
    Settings.WeightedBlendables.Array.Reset();
    if (CameraOwner)
    {
        CameraOwner->RemoveCameraModifier(this);
    }
}

bool UTerCameraModifier_ShieldTransition::ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV)
{
    const UWorld* World = GetWorld();
    if (!Material || !CameraOwner || !World)
    {
        FinishEffect();
        return false;
    }
    const float Now = World->GetTimeSeconds();
    if (Now >= StartTime + TransitionDuration + FadeDuration)
    {
        FinishEffect();
        return false;
    }
    UpdateCurveProgress(Now);
    CameraOwner->AddCachedPPBlend(Settings, 1.0f);
    return false;
}
