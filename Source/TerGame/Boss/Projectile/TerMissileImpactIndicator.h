#pragma once

#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "TerMissileImpactIndicator.generated.h"

class UCurveFloat;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UTextRenderComponent;
class USceneComponent;
class UNiagaraComponent;

// --- BP가 구성한 착탄 경고를 진행도와 공통 블링크로 제어한다. 시각 컴포넌트는 생성하지 않는다.
UCLASS(Blueprintable)
class TERGAME_API ATerMissileImpactIndicator : public AActor
{
    GENERATED_BODY()

public:
    ATerMissileImpactIndicator();

    // --- BP에서 구성한 원의 기준 반지름(cm). 실제 폭발 반경에 맞춰 수평 배율만 적용한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Indicator", meta=(ClampMin="1", Units="cm"))
    float ReferenceRadius = 200.0f;

    // --- 경고 문구가 켜질 비행 진행도(0~1). 문구/위치/방향/폰트는 BP Text Render에서 조절한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Indicator|Reveal", meta=(ClampMin="0", ClampMax="1"))
    float TextRevealStart = 0.45f;

    // --- X=비행 진행도, Y=그리드 강도 진행도(0~1). 간격/크기/길이는 바꾸지 않는다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Indicator|Reveal")
    TObjectPtr<UCurveFloat> GridIntensityCurve;

    // --- Rotate 태그가 지정된 공중 링/경고 띠의 월드 Z축 회전 속도(도/초). 음수는 역방향, 0은 정지.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Indicator|Rotation", meta=(Units="deg/s"))
    float RotationSpeed = 25.0f;

    // --- 착탄 후 전체 블링크 시간(월드 초). 짧을수록 빠르게 반복하며 완료 후 경고 Actor를 제거한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Indicator|Exit", meta=(ClampMin="0", Units="s"))
    float BlinkDuration = 0.24f;

    // --- 착탄 후 켜짐/꺼짐 반복 횟수.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Indicator|Exit", meta=(ClampMin="1"))
    int32 BlinkCount = 3;

    // 경고 시작 소리. 미사일이 Initialize 전에 자신의 태그로 덮어쓴다.
    FGameplayTag WarningSoundTag;

    void Initialize(float Radius, const FVector& GroundNormal, float Duration = 1.6f);
    void SetFlightProgress(float Progress);
    void BeginImpact();
    virtual void Tick(float DeltaSeconds) override;

private:
    struct FVisual
    {
        TWeakObjectPtr<UStaticMeshComponent> Mesh;
        TWeakObjectPtr<UMaterialInstanceDynamic> Material;
        float RevealStart = 0.0f;
        float RevealEnd = 0.0f;
        bool bGrid = false;
    };

    TArray<FVisual> Visuals;
    TArray<TWeakObjectPtr<UTextRenderComponent>> WarningTexts;
    TArray<TWeakObjectPtr<USceneComponent>> RotatingComponents;
    TWeakObjectPtr<UNiagaraComponent> NiagaraVisual;
    float NiagaraStartTime = 0.0f;
    float LastProgress = -1.0f;
    float LastGridProgress = -1.0f;
    float ExitElapsed = 0.0f;
    bool bExiting = false;
};
