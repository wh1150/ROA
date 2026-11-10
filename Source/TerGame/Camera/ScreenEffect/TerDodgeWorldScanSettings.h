#pragma once

#include "CoreMinimal.h"
#include "TerDodgeWorldScanSettings.generated.h"

class UCurveFloat;
class UMaterialInterface;

USTRUCT(BlueprintType)
struct TERGAME_API FTerDodgeWorldScanSettings
{
    GENERATED_BODY()

    // --- 저스트 회피 성공 시 월드 그리드·탈색·청색 확산 효과를 실행한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(DisplayName="Enable World Scan"))
    bool bEnabled = true;

    // --- 월드 표면용 PP MI. 플레이어·무기·스겟·적군은 임시 Custom Depth 마스크로 제외한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    TObjectPtr<UMaterialInterface> Material;

    // --- 발동 순간 캐릭터 위치에서 퍼지는 최대 반지름(m). 중심은 발동 이후 이동하지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0.1", Units="m"))
    float RadiusMeters = 20.0f;

    // --- 최대 반경까지 퍼지는 시간(월드 초). 0이면 즉시 채운다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Timing", meta=(ClampMin="0", Units="s"))
    float ExpandDuration = 0.4f;

    // --- 확산 완료 후 유지 시간(월드 초).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Timing", meta=(ClampMin="0", Units="s"))
    float HoldDuration = 0.35f;

    // --- 유지 후 전체 효과가 투명해지는 시간(월드 초). 0이면 즉시 종료한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Timing", meta=(ClampMin="0", Units="s"))
    float FadeOutDuration = 0.3f;

    // --- X=확산 시간 0~1, Y=반경 진행도 0~1. 비우면 SmoothStep이다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Timing")
    TObjectPtr<UCurveFloat> ExpandCurve;

    // --- X=소멸 시간 0~1, Y=불투명도 1~0. 마지막은 항상 0으로 종료한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Timing")
    TObjectPtr<UCurveFloat> FadeOutCurve;

    // --- 확산 중심 쪽의 진한 청색. 머티리얼의 CenterColor를 재생 시 이 값으로 덮어쓴다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Color")
    FLinearColor CenterColor = FLinearColor(0.015f, 0.045f, 0.24f, 1.0f);

    // --- 현재 확산 경계의 색. 기본은 흰색이며 안쪽으로 갈수록 CenterColor로 변한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Color")
    FLinearColor FrontColor = FLinearColor::White;

    float GetDuration() const;
    float GetProgress(float Age) const;
    float GetOpacity(float Age) const;
};
