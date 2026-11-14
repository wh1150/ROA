#pragma once

#include "Camera/CameraModifier.h"
#include "TerCameraModifier_InventoryEntry.generated.h"

class UMaterialInstanceDynamic;
class UTerInventoryPlayerWidget;
class UMeshComponent;
class APawn;

// --- 인벤토리 배경 효과를 소유 플레이어의 최종 카메라에 합성한다. 시퀀스 카메라 교체도 따른다.
UCLASS()
class TERGAME_API UTerCameraModifier_InventoryEntry : public UCameraModifier
{
    GENERATED_BODY()

public:
    void Initialize(UMaterialInstanceDynamic* Material, UTerInventoryPlayerWidget* PlayerPanel,
        APawn* Pawn, float Duration);
    // --- 위젯이 닫힌 뒤에도 현재 진행 지점에서 역재생하고 완료 시 마스크와 modifier를 정리한다.
    void BeginExit();
    void FinishEffect();
    void ReleaseBodyMask();
    virtual bool ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV) override;

protected:
    virtual void BeginDestroy() override;

private:
    void MaskActor(AActor* Actor);
    void HandleActorSpawned(AActor* Actor);
    void UnbindActorSpawned();
    TWeakObjectPtr<APawn> MaskPawn;
    FDelegateHandle ActorSpawnedHandle;

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> EntryMaterial;

    TWeakObjectPtr<UTerInventoryPlayerWidget> Panel;
    FPostProcessSettings PostProcessSettings;
    int32 LastStencil = INDEX_NONE;
    int32 OwnedStencil = 0;
    float StartTime = 0.0f;
    float TimelineDuration = 0.0f;
    FTimerHandle ExitTimer;

    struct FMeshMaskState
    {
        TWeakObjectPtr<UMeshComponent> Mesh;
        bool bRenderCustomDepth = false;
        int32 Stencil = 0;
    };
    TArray<FMeshMaskState> MeshMasks;
};
