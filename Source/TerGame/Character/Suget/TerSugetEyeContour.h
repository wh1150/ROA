#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "TerSugetEyeContour.generated.h"

class UMaterialInterface;

// --- 윤곽점과 양쪽 베지어 핸들. 핸들은 점에 대한 상대 좌표라 점 이동 시 함께 이동한다.
USTRUCT(BlueprintType)
struct TERGAME_API FTerSugetContourPoint
{
    GENERATED_BODY()

    // --- BP: 눈 편집 영역의 좌표. X는 오른쪽, Y는 아래로 증가한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Contour")
    FVector2D Position = FVector2D(0.5, 0.5);

    // --- BP: 이전 윤곽 구간의 곡률을 조절하는 상대 핸들.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Contour")
    FVector2D Incoming = FVector2D::ZeroVector;

    // --- BP: 다음 윤곽 구간의 곡률을 조절하는 상대 핸들.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Contour")
    FVector2D Outgoing = FVector2D::ZeroVector;

    // --- BP: 편집기에서 핸들을 움직이면 반대 핸들도 대칭으로 연결한다. 끄면 모서리를 만든다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Contour")
    bool bSmooth = true;
};

// --- Face Editor가 재사용하는 8점 윤곽 데이터와 평가 기능. 8점의 번호와 순서를 고정하고 마지막 점을 첫 점에 연결한다.
UCLASS(BlueprintType)
class TERGAME_API UTerSugetEyeContour : public UDataAsset
{
    GENERATED_BODY()

  public:
    UTerSugetEyeContour();

    static constexpr int32 PointCount = 8;

    // --- BP: 고정 8점 목록. 점 추가·삭제 없이 위치와 핸들만 편집한다.
    UPROPERTY(EditAnywhere, EditFixedSize, BlueprintReadOnly, Category = "Contour")
    TArray<FTerSugetContourPoint> Points;

    // --- BP: Point0~7 / Handle0~7을 읽는 윤곽 머티리얼. 편집 미리보기에는 UI 머티리얼을 지정한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Contour|Preview")
    TObjectPtr<UMaterialInterface> PreviewMaterial;

    // --- 8점·유한 좌표 규격을 확인한다. 잘못된 목록은 렌더러에 전달하지 않는다.
    UFUNCTION(BlueprintPure, Category = "Contour")
    bool IsValidContour() const;

    // --- 얼굴 기본값과 편집기에서 같은 8점 타원 윤곽을 만든다.
    static TArray<FTerSugetContourPoint> MakeDefaultPoints();

    // --- 같은 번호끼리 위치와 두 핸들을 보간한다. 입력 규격이 다르면 출력은 변경하지 않는다.
    static bool BlendPoints(const TArray<FTerSugetContourPoint>& A,
        const TArray<FTerSugetContourPoint>& B, float Alpha, TArray<FTerSugetContourPoint>& Result);

    // --- 하나의 닫힌 베지어 구간을 평가한다. 다음 점은 마지막에서 첫 점으로 이어진다.
    FVector2D EvaluateSegment(int32 Index, float Alpha) const;
};
