#include "Camera/Modifier/TerCameraModifier_ShieldTransition.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "Curves/CurveFloat.h"
#include "Materials/MaterialInstanceDynamic.h"

void UTerCameraModifier_ShieldTransition::Play(UMaterialInterface* Parent, const bool bRestore,
    const float Duration, const float FadeOutDuration, UCurveFloat* Curve)
{
    if (!Parent || !Parent->IsPostProcessMaterial() || !GetWorld())
    {
        FinishEffect();
        return;
    }
    const float Now = GetWorld()->GetTimeSeconds();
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
    const float CurveProgress = Time >= 1.0f ? 1.0f : Time <= 0.0f ? 0.0f
        : ProgressCurve ? FMath::Clamp(ProgressCurve->GetFloatValue(Time), 0.0f, 1.0f) : Time;
    return FMath::Lerp(StartProgress, TargetProgress, CurveProgress);
}

void UTerCameraModifier_ShieldTransition::UpdateCurveProgress(const float Now)
{
    if (!ProgressCurve || !Material) return;
    const float Progress = EvaluateProgress(Now);
    if (Progress != LastCurveProgress)
    {
        Material->SetScalarParameterValue(TEXT("ProgressOverride"), Progress);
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
    if (!Material || !CameraOwner || !GetWorld()
        || GetWorld()->GetTimeSeconds() >= StartTime + TransitionDuration + FadeDuration)
    {
        FinishEffect();
        return false;
    }
    UpdateCurveProgress(GetWorld()->GetTimeSeconds());
    CameraOwner->AddCachedPPBlend(Settings, 1.0f);
    return false;
}
