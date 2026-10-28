#pragma once

#include "Camera/CameraModifier.h"
#include "Camera/Effect/TerDodgeRadarSettings.h"
#include "Engine/OverlapResult.h"
#include "TerCameraModifier_DodgeRadar.generated.h"

class APawn;
class UTexture2D;
class UMaterialInstanceDynamic;
class UTerCombatComponent;
class UPrimitiveComponent;

// --- 저스트 회피 성공 후 바닥 링과 주변 적 발밑 인디케이터를 합성한다. HUD 위젯은 생성하지 않는다.
UCLASS()
class TERGAME_API UTerCameraModifier_DodgeRadar : public UCameraModifier
{
    GENERATED_BODY()

public:
    UTerCameraModifier_DodgeRadar();
    void Play(APawn* Pawn, const FTerDodgeRadarSettings& InSettings, AActor* DodgeTarget = nullptr);
    void Stop();
    virtual bool ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV) override;

private:
    friend class FTerDodgeRadarRuntimeTest;

    struct FTrackedTarget
    {
        TWeakObjectPtr<APawn> Pawn;
        TWeakObjectPtr<UTerCombatComponent> Combat;
    };

    struct FLabelVisual
    {
        TWeakObjectPtr<UPrimitiveComponent> Component;
        FQuat AuthoredRotation = FQuat::Identity;
    };

    struct FDistanceLabel
    {
        TWeakObjectPtr<ATerDodgeRadarLabelActor> Actor;
        TArray<FLabelVisual, TInlineAllocator<2>> Visuals;
        FVector GroundProbe = FVector(UE_BIG_NUMBER);
        float GroundZ = 0.0f;
        float NextGroundProbeTime = 0.0f;
        bool bHasGround = false;
    };

    static FVector GetFeetLocation(const AActor* Actor);
    void RefreshTargets(const FVector& Center);
    void UpdateTargetTexture();
    void ConfigureMaterial();
    void InitializeDistanceLabels();
    void UpdateDistanceLabels(const FVector& Center, const FVector& Progress,
        const FVector& CameraLocation, bool bVisible);
    void DestroyDistanceLabels();

    UPROPERTY(Transient)
    FTerDodgeRadarSettings RadarSettings;

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> Material;

    UPROPERTY(Transient)
    TObjectPtr<UTexture2D> TargetTexture;

    TWeakObjectPtr<APawn> PlayerPawn;
    // --- 마지막 회피 대상만 약하게 참조한다. 대상 소멸/수평 방향 상실 시 마지막 유효 방향을 유지한다.
    TWeakObjectPtr<AActor> LastDodgeTarget;
    FVector LabelDirection = FVector::ForwardVector;
    TArray<FTrackedTarget> Targets;
    TArray<FOverlapResult> OverlapScratch;
    TSet<TWeakObjectPtr<APawn>> TargetScratch;
    TArray<FVector4f> TargetPixels;
    TArray<FDistanceLabel> DistanceLabels;
    FPostProcessSettings PostProcess;
    FVector TextureOrigin = FVector::ZeroVector;
    FVector LastPlayerCenter = FVector(UE_BIG_NUMBER);
    FVector LastRingProgress = FVector(-1.0);
    float LastOpacity = -1.0f;
    float StartTime = 0.0f;
    float NextSearchTime = 0.0f;
    int32 TextureWidth = 0;
    int32 LastTargetCount = INDEX_NONE;
};
