#pragma once

#include "CoreMinimal.h"
#include "TerSugetFaceTypes.generated.h"

UENUM(BlueprintType)
enum class ETerSugetFaceEye : uint8
{
    Both,
    Left,
    Right
};

// 화면 좌우 기준 눈 설정. 중심과 크기는 바이저 UV0 단위다.
USTRUCT(BlueprintType)
struct TERGAME_API FTerSugetEyeSettings
{
    GENERATED_BODY()

    // BP: U는 오른쪽, V는 아래쪽으로 증가한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eye")
    FVector2D Center = FVector2D(0.28125, 0.5);

    // BP: 눈의 전체 폭/높이의 절반. 0보다 큰 값으로 적용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eye", meta=(ClampMin="0.0001"))
    FVector2D HalfSize = FVector2D(0.09375, 0.125);

    // BP: 화면 기준 시계 방향 회전각.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eye", meta=(Units="deg"))
    float Rotation = 0.0f;

    // BP: UV의 V축 단위 반경. 눈의 반크기를 초과하지 않게 제한한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eye", meta=(ClampMin="0"))
    float CornerRadius = 0.046875f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eye")
    FLinearColor Color = FLinearColor(0.1f, 0.8f, 1.0f);

    // BP: 발광 배수. 색상과 별도로 조절한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eye", meta=(ClampMin="0"))
    float Emission = 1.0f;
};
