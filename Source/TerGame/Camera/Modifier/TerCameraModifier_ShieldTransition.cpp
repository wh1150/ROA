#include "Camera/Modifier/TerCameraModifier_ShieldTransition.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

void UTerCameraModifier_ShieldTransition::Play(UMaterialInterface* Parent, const bool bRestore,
    const float Duration, const float FadeOutDuration)
{
    if (!Parent || !Parent->IsPostProcessMaterial() || !GetWorld())
    {
        FinishEffect();
        return;
    }
    const float Now = GetWorld()->GetTimeSeconds();
    const bool bActive = Material && Now < StartTime + TransitionDuration + FadeDuration;
    const float PreviousProgress = bActive
        ? FMath::Lerp(StartProgress, TargetProgress,
            FMath::Clamp((Now - StartTime) / FMath::Max(TransitionDuration, 0.001f), 0.0f, 1.0f))
        : (bRestore ? 0.0f : 1.0f);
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
    // 타이밍은 시작할 때만 전달하고, 진행·페이드는 셰이더가 계산한다.
    Material->SetScalarParameterValue(TEXT("EffectStartTime"), StartTime);
    Material->SetScalarParameterValue(TEXT("StartProgress"), StartProgress);
    Material->SetScalarParameterValue(TEXT("TargetProgress"), TargetProgress);
    Material->SetScalarParameterValue(TEXT("TransitionDuration"), TransitionDuration);
    Material->SetScalarParameterValue(TEXT("FadeOutDuration"), FadeDuration);
}

void UTerCameraModifier_ShieldTransition::FinishEffect()
{
    Material = nullptr;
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
    CameraOwner->AddCachedPPBlend(Settings, 1.0f);
    return false;
}
