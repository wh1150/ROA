#pragma once

#include "CoreMinimal.h"
#include "Curves/CurveFloat.h"
#include "TerDashScreenEffect.generated.h"

USTRUCT(BlueprintType)
struct TERGAME_API FTerDashEllipseSettings
{
    GENERATED_BODY()

    // --- 선명한 타원의 전체 가로/세로 크기. 뷰포트 높이를 1로 사용해 해상도·종횡비와 독립적이다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0.01"))
    FVector2D Size = FVector2D(0.9, 0.5);

    // --- 타원 중심에서 플레이어까지의 거리. 뷰포트 높이 기준이며 대쉬 방향으로 적용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0"))
    float PlayerOffset = 0.15f;

    // --- 타원 경계 밖의 부드러운 증가 폭. 타원 반지름 대비 비율이며 클수록 완만하다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0.01"))
    float Feather = 0.4f;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerDashScreenChannel
{
    GENERATED_BODY()

    // --- 생성·소멸을 포함한 재생 시간(월드 초). 0이면 이 채널을 사용하지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0", Units="s"))
    float Duration = 0.35f;

    // --- 최대 거리(렌더 픽셀). Blur는 블러 반경, Chromatic은 R/B 분리 거리다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(ClampMin="0"))
    float Strength = 6.0f;

    // --- X=정규화 시간 0~1, Y=강도 0~1. 비우면 초반 15%에 생성 후 부드럽게 소멸한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    TObjectPtr<UCurveFloat> Curve;

    float Evaluate(float Age, float InitialStrength) const;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerDashScreenProfile
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    FTerDashScreenChannel Blur;

    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    FTerDashScreenChannel Chromatic;
};
