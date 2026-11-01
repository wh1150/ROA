#pragma once

#include "Camera/CameraModifier.h"
#include "Camera/Effect/TerDodgeWorldScanSettings.h"
#include "Components/PrimitiveComponent.h"
#include "TerCameraModifier_DodgeWorldScan.generated.h"

class UMaterialInstanceDynamic;
class UPrimitiveComponent;
class APawn;

// --- 발동 지점의 월드 표면에 그리드·탈색·청색 확산을 합성한다. UI 레이아웃은 변경하지 않는다.
UCLASS()
class TERGAME_API UTerCameraModifier_DodgeWorldScan : public UCameraModifier
{
    GENERATED_BODY()

public:
    UTerCameraModifier_DodgeWorldScan();
    void Play(APawn* Pawn, const FTerDodgeWorldScanSettings& InSettings);
    void Stop();
    virtual bool ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV) override;

private:
    friend class UTerScreenEffectChannel_DodgeWorldScanBridge;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UMaterialInstanceDynamic>> MaterialCache;

    uint64 ScreenEffectSerial = 0;
    bool bScreenEffectDriven = false;
    float ScreenEffectAge = 0.0f;
    float ScreenEffectWeight = 1.0f;

    friend class FTerDodgeWorldScanRuntimeTest;

    struct FPrimitiveMask
    {
        TWeakObjectPtr<UPrimitiveComponent> Component;
        bool bCustomDepth = false;
        int32 Stencil = 0;
        ERendererStencilMask WriteMask = ERendererStencilMask::ERSM_Default;
    };

    bool InitializeMask();
    bool IsMaskActor(const AActor* Actor) const;
    void MaskActor(AActor* Actor);
    void MaskPrimitive(UPrimitiveComponent* Mesh);
    void OnActorSpawned(AActor* Actor);
    void UpdatePendingMasks();

    UPROPERTY(Transient)
    FTerDodgeWorldScanSettings Settings;

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> Material;

    TWeakObjectPtr<APawn> PlayerPawn;
    TArray<FPrimitiveMask> PrimitiveMasks;
    TSet<TWeakObjectPtr<AActor>> MaskedActors;
    TSet<TWeakObjectPtr<UPrimitiveComponent>> MaskedPrimitives;
    TArray<TWeakObjectPtr<AActor>> PendingActors;
    FDelegateHandle SpawnHandle;
    FPostProcessSettings PostProcess;
    float StartTime = 0.0f;
    float LastProgress = -1.0f;
    float LastOpacity = -1.0f;
    int32 MaskStencil = 0;

    static const FName ExclusionTag;
};
