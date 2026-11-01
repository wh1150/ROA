#pragma once

#include "Camera/CameraModifier.h"
#include "Camera/Effect/TerDashScreenEffect.h"
#include "TerCameraModifier_DashScreen.generated.h"

class APawn;
class UMaterialInterface;
class UMaterialInstanceDynamic;

// --- 메시지로 시작한 대쉬의 화면 타원 마스크를 최종 카메라에 합성한다. HUD 계층은 건드리지 않는다.
UCLASS()
class TERGAME_API UTerCameraModifier_DashScreen : public UCameraModifier
{
    GENERATED_BODY()

public:
    UTerCameraModifier_DashScreen();
    void Play(APawn* Pawn, UMaterialInterface* Parent, const FVector& Direction,
        const FTerDashEllipseSettings& Horizontal, const FTerDashEllipseSettings& Vertical,
        const FTerDashScreenProfile& Profile, bool bPerfect);
    void Stop();
    virtual bool ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV) override;

private:
    friend struct FTerScreenEffectContext;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UMaterialInstanceDynamic>> MaterialCache;

    uint64 ScreenEffectSerial = 0;
    bool bScreenEffectDriven = false;
    float ScreenEffectAge = 0.0f;
    float ScreenEffectWeight = 1.0f;

    friend class FTerDashScreenEffectTest;

    static FVector2D GetDirectionAxis(const FVector& Direction, const FRotator& CameraRotation);
    static FVector2D GetEllipseCenter(const FVector2D& PlayerCenter, const FVector2D& Axis,
        float Offset, float AspectRatio);
    bool GetPlayerCenter(const FMinimalViewInfo& POV, FVector2D& Center, float& AspectRatio) const;
    void SetStrengths(float Blur, float Chromatic);

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> Material;

    UPROPERTY(Transient)
    FTerDashScreenProfile ActiveProfile;

    TWeakObjectPtr<APawn> PlayerPawn;
    FPostProcessSettings Settings;
    FTerDashEllipseSettings Ellipse;
    FVector2D DirectionAxis = FVector2D(1.0, 0.0);
    FVector2D LastCenter = FVector2D(-1.0, -1.0);
    float LastAspectRatio = -1.0f;
    float StartTime = 0.0f;
    float InitialBlur = 0.0f;
    float InitialChromatic = 0.0f;
    float LastBlur = 0.0f;
    float LastChromatic = 0.0f;
    bool bPerfectActive = false;
};
