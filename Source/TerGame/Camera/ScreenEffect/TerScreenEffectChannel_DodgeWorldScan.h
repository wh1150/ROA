#pragma once

#include "Camera/ScreenEffect/TerScreenEffectChannel.h"
#include "Camera/Effect/TerDodgeWorldScanSettings.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/Scene.h"
#include "TerScreenEffectChannel_DodgeWorldScan.generated.h"

class APawn;
class UMaterialInstanceDynamic;

USTRUCT()
struct FTerDodgeWorldScanMaterialCache
{
    GENERATED_BODY()

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> MID;

    FVector Origin = FVector::ZeroVector;
    FLinearColor CenterColor = FLinearColor::Black;
    FLinearColor FrontColor = FLinearColor::Black;
    float Radius = 0.0f;
    float Progress = -1.0f;
    float Opacity = -1.0f;
    int32 Stencil = 0;
    bool bInitialized = false;
};

/** Owns one world-mask session and reusable materials for the camera runtime. */
UCLASS()
class TERGAME_API UTerScreenEffectChannel_DodgeWorldScan : public UTerScreenEffectChannel
{
    GENERATED_BODY()

public:
    /** Pure timing conversion; legacy Settings functions retain their original meaning. */
    static FTerDodgeWorldScanSettings ResolveTiming(const FTerDodgeWorldScanSettings& Settings,
        float TotalDuration);

    virtual int32 GetSubmissionOrder() const override;
    virtual void Submit(const FTerScreenEffectContext& Context) override;

protected:
    virtual bool Start(const FTerScreenEffectContext& Context, const FTerScreenEffectState& State) override;
    virtual void Update(const FTerScreenEffectContext& Context, const FTerScreenEffectState& State) override;
    virtual void Stop() override;

private:
    struct FPrimitiveMask
    {
        TWeakObjectPtr<UPrimitiveComponent> Component;
        bool bCustomDepth = false;
        int32 Stencil = 0;
        ERendererStencilMask WriteMask = ERendererStencilMask::ERSM_Default;
    };

    bool InitializeMask(const FTerScreenEffectContext& Context);
    bool IsMaskActor(const AActor* Actor) const;
    void MaskActor(AActor* Actor);
    void MaskPrimitive(UPrimitiveComponent* Mesh);
    void OnActorSpawned(AActor* Actor);
    void UpdatePendingMasks();

    UPROPERTY(Transient)
    TArray<FTerDodgeWorldScanMaterialCache> Materials;

    UPROPERTY(Transient)
    FTerDodgeWorldScanSettings Settings;

    UPROPERTY(Transient)
    FPostProcessSettings PostProcess;

    TWeakObjectPtr<APawn> PlayerPawn;
    TWeakObjectPtr<UWorld> SessionWorld;
    TArray<FPrimitiveMask> PrimitiveMasks;
    TSet<TWeakObjectPtr<AActor>> MaskedActors;
    TSet<TWeakObjectPtr<UPrimitiveComponent>> MaskedPrimitives;
    TArray<TWeakObjectPtr<AActor>> PendingActors;
    FDelegateHandle SpawnHandle;
    FVector Origin = FVector::ZeroVector;
    FLinearColor CenterColor = FLinearColor::Black;
    FLinearColor FrontColor = FLinearColor::Black;
    float Radius = 0.0f;
    float Age = 0.0f;
    float TotalDuration = 0.0f;
    float Weight = 0.0f;
    int32 MaterialIndex = INDEX_NONE;
    int32 MaskStencil = 0;

    static const FName ExclusionTag;
};
