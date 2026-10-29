#pragma once

#include "CoreMinimal.h"
#include "Slate/WidgetTransform.h"
#include "TerHUDMotionTypes.generated.h"

class UCurveFloat;

USTRUCT(BlueprintType)
struct TERGAME_API FTerHUDMotionTiming
{
    GENERATED_BODY()

    // --- 현재 표시량에서 최대 효과까지 도달하는 시간(초).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0", Units="s"))
    float EnterDuration = 0.08f;

    // --- 최대 효과를 유지하는 시간(초).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0", Units="s"))
    float HoldDuration = 0.04f;

    // --- 원래 BP 배치로 복귀하는 시간(초).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0", Units="s"))
    float ReturnDuration = 0.22f;

    // --- 진입/복귀의 X=시간0~1, Y=진행률0~1. None이면 선형이다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    TObjectPtr<UCurveFloat> EnterCurve;

    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    TObjectPtr<UCurveFloat> ReturnCurve;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerHUDMotionProfile
{
    GENERATED_BODY()

    // --- 포인트의 중심→바깥 방향 이동량(Slate 단위). 음수이면 화면 중심으로 모인다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    FVector2D Translation = FVector2D(28.0, 18.0);

    // --- 좌우·상하 포인트 방향에 따라 부호가 반전되는 회전(도).
    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    float Angle = 1.5f;

    // --- 포인트 방향에 따라 반전되는 UMG 쉬어(도).
    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    FVector2D Shear = FVector2D(1.5, 1.0);

    // --- X=좌우 원근, Y=상하 원근. 0이면 Retainer 캡처 없이 일반 UMG로 표시한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="-0.3", ClampMax="0.3"))
    FVector2D Perspective = FVector2D(0.045, 0.025);

    // --- 측면 대쉬에서 반대쪽 UI를 더 크게 이동시키는 비율. 0=동일, 0.5=1.5배/0.5배.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0", ClampMax="1"))
    float SideBias = 0.5f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    FTerHUDMotionTiming Timing;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerHUDMotionPoint
{
    GENERATED_BODY()

    // --- Designer에서 Extension Point를 감싼 Retainer 이름. Full은 등록하지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    FName WidgetName;

    // --- 화면 중심 기준 방향. 좌상(-1,-1), 우하(1,1), 중앙(0,0).
    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    FVector2D Direction = FVector2D::ZeroVector;

    // --- 해당 포인트의 이동·회전·쉬어·원근 강도 배율. 0이면 효과를 적용하지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0"))
    float Strength = 1.0f;
};

// --- 진입→유지→복귀 공통 시계. 재요청은 현재 표시값에서 이어진다.
struct TERGAME_API FTerHUDMotionPulse
{
    float Age = 0.0f;
    float Start = 0.0f;
    float Value = 0.0f;
    bool bActive = false;
    void Play();
    void Update(float Seconds, const FTerHUDMotionTiming& Timing);
};


