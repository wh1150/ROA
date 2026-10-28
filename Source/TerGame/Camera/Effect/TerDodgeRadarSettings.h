#pragma once

#include "CoreMinimal.h"
#include "TerDodgeRadarSettings.generated.h"

class UCurveFloat;
class UMaterialInterface;
class ATerDodgeRadarLabelActor;

USTRUCT(BlueprintType)
struct TERGAME_API FTerDodgeRadarSettings
{
    GENERATED_BODY()

    // --- 저스트 회피 레이더 전체 On/Off. 링·적 인디케이터·거리 텍스트·수직선을 함께 제어한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(DisplayName="Enable Dodge Radar"))
    bool bEnabled = true;

    // --- 바닥의 링·방향 인디케이터를 그릴 PP MI. 비우면 효과를 사용하지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    TObjectPtr<UMaterialInterface> Material;

    // --- 등장 순서대로 지정하는 세 링의 반지름(m). X=첫 번째, Y=두 번째, Z=세 번째.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0.1"))
    FVector RingRadiiMeters = FVector(3.0, 6.0, 10.0);

    // --- 기준 링 색. 월드 화면을 어둡게 하지 않고 각 링의 색상에만 밝기를 곱한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    FLinearColor RingColor = FLinearColor(0.08f, 0.55f, 1.0f, 0.8f);

    // --- 등장 순서별 링 밝기. 기본은 3m=1, 6m=0.65, 10m=0.35다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0"))
    FVector RingBrightness = FVector(1.0, 0.65, 0.35);

    // --- 링의 전체 선 두께(cm). 픽셀 미분으로 경계 AA를 적용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0.1", Units="cm"))
    float RingWidth = 8.0f;

    // --- 각 링이 커지며 등장하는 시간(월드 초).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0", Units="s"))
    float RevealDuration = 0.15f;

    // --- 다음 링의 등장 시작까지 간격(월드 초).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0", Units="s"))
    float RingInterval = 0.12f;

    // --- X=정규화 등장 시간 0~1, Y=등장률 0~1. 비우면 SmoothStep을 사용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    TObjectPtr<UCurveFloat> RevealCurve;

    // --- 마지막 링 등장 완료 후 함께 유지하는 시간(월드 초).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0", Units="s"))
    float HoldDuration = 0.8f;

    // --- 유지 후 공통 블링크로 사라지는 시간(월드 초). 0이면 즉시 종료한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0", Units="s"))
    float BlinkDuration = 0.45f;

    // --- 종료 블링크의 켜짐/꺼짐 반복 횟수.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="1"))
    int32 BlinkCount = 3;

    // --- 주변 적 검색 반경(m). 이 안의 유효한 락온 대상마다 인디케이터를 표시한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0.1"))
    float EnemyRadiusMeters = 20.0f;

    // --- 새 적/검색 범위 변경을 확인하는 간격(월드 초). 기존 적의 발 위치는 매 프레임 추적한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0.05", Units="s"))
    float SearchInterval = 0.2f;

    // --- 플레이어 발밑에서 인디케이터가 시작하는 거리(cm). 가까운 적은 자동으로 줄인다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0", Units="cm"))
    float IndicatorStart = 150.0f;

    // --- 길게 늘어난 인디케이터의 최대 반폭(cm). 끝점은 적 발밑이다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="1", Units="cm"))
    float IndicatorWidth = 60.0f;

    // --- 적 방향 표시 색과 불투명도. 링 색/밝기와 독립적이다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    FLinearColor IndicatorColor = FLinearColor(1.0f, 0.015f, 0.01f, 0.6f);

    // --- 기준 바닥 높이와 허용하는 차이(cm). 벽은 표면 노멀로 제외하며 단차는 이 값으로 조절한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="1", Units="cm"))
    float GroundHeightTolerance = 100.0f;

    // --- Text Render의 외형/폰트/크기를 구성한 BP 클래스. 각 링의 정면/후면에 하나씩 생성한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Distance Labels")
    TSubclassOf<ATerDodgeRadarLabelActor> DistanceLabelClass;

    // --- 각 표기 지점의 실제 바닥에서 텍스트까지의 Z 높이(cm). 300이면 바닥 위 3m다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Distance Labels", meta=(Units="cm"))
    float DistanceLabelHeight = 300.0f;

    float GetRevealEnd() const;
    float GetEndTime() const;
    FVector GetRingProgress(float Age) const;
    float GetOpacity(float Age) const;
};
