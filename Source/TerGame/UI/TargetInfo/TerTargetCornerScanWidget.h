#pragma once

#include "CoreMinimal.h"
#include "UI/TargetInfo/TerTargetInfoWidget.h"
#include "TerTargetCornerScanWidget.generated.h"

// --- 모서리·점은 계산해서 그리고, 배경 Image 구성과 배치는 BP에 맡긴다.
UCLASS(Blueprintable)
class TERGAME_API UTerTargetCornerScanWidget : public UTerUIUserWidget
{
    GENERATED_BODY()

public:
    UTerTargetCornerScanWidget(const FObjectInitializer& ObjectInitializer);

    // --- 표시 박스만 부드럽게 추적한다. 끄면 원래 렌더박스를 즉시 따라간다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan|Tracking")
    bool bDampedTracking = true;

    // --- 중심 위치의 기본 지수 보간 속도(1/초). 높을수록 빠르게 따라간다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan|Tracking|Position",
        meta = (ClampMin = "0", EditCondition = "bDampedTracking", EditConditionHides))
    float PositionTrackingSpeed = 10.0f;

    // --- 중심 오차 / 화면 짧은 변에 곱해 기본 속도에 더한다. 멀수록 빠르게 따라잡는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan|Tracking|Position",
        meta = (ClampMin = "0", EditCondition = "bDampedTracking", EditConditionHides))
    float PositionDistanceGain = 80.0f;

    // --- 거리 가속을 포함한 위치 추적 속도의 상한(1/초). 기본 속도보다 낮으면 기본 속도가 우선한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan|Tracking|Position",
        meta = (ClampMin = "0", EditCondition = "bDampedTracking", EditConditionHides))
    float MaxPositionTrackingSpeed = 35.0f;

    // --- 중심 오차가 화면 짧은 변의 이 비율 이내이면 이동하지 않는다. 0.002는 0.2%다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan|Tracking|Position",
        meta = (ClampMin = "0", ClampMax = "0.1", EditCondition = "bDampedTracking", EditConditionHides))
    float PositionDeadZone = 0.002f;

    // --- 박스 너비·높이의 기본 지수 보간 속도(1/초). 위치보다 낮추면 크기 떨림이 줄어든다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan|Tracking|Size",
        meta = (ClampMin = "0", EditCondition = "bDampedTracking", EditConditionHides))
    float SizeTrackingSpeed = 6.0f;

    // --- 크기 차이 / 화면 짧은 변에 곱해 크기 추적 속도에 더한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan|Tracking|Size",
        meta = (ClampMin = "0", EditCondition = "bDampedTracking", EditConditionHides))
    float SizeDistanceGain = 40.0f;

    // --- 거리 가속을 포함한 크기 추적 속도의 상한(1/초).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan|Tracking|Size",
        meta = (ClampMin = "0", EditCondition = "bDampedTracking", EditConditionHides))
    float MaxSizeTrackingSpeed = 24.0f;

    // --- 너비·높이 차이가 화면 짧은 변의 이 비율 이내이면 크기를 유지한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan|Tracking|Size",
        meta = (ClampMin = "0", ClampMax = "0.1", EditCondition = "bDampedTracking", EditConditionHides))
    float SizeDeadZone = 0.001f;

    // --- 최초 표시·타겟 변경 때 이전 대상의 추적 이력을 버린다.
    UFUNCTION(BlueprintCallable, Category = "Corner Scan|Tracking")
    void ResetTracking();

    // --- BP 배경 Image에 전달할 UI 머티리얼. None이면 Image 배경을 숨긴다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, BlueprintSetter = SetBackgroundMaterial,
        Category = "Corner Scan|Background")
    TObjectPtr<UMaterialInterface> BackgroundMaterial;

    // --- 배경색/불투명도 배율. 머티리얼 자체 색상·알파에 곱한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corner Scan|Background")
    FLinearColor BackgroundTint = FLinearColor::White;

    UFUNCTION(BlueprintCallable, Category = "Corner Scan|Background")
    void SetBackgroundMaterial(UMaterialInterface* Material);

    // --- 소멸 진행에 따라 배경도 함께 사라진다. BP 위젯 계층이나 슬롯은 변경하지 않는다.
    void SetMarkerState(const FGeometry& SourceGeometry, const FBox2D& Bounds,
        const FTerTargetCornerScanSettings& Settings, float Elapsed, float EraseStart,
        float Expansion, float Thickness, FLinearColor Color, bool bVisible,
        const FMargin& InBackgroundPadding, const FMargin& InCornerPadding = FMargin(0.0f),
        const FMargin& InCornerInsetRatio = FMargin(0.0f), float DeltaTime = 0.0f,
        float InCornerReveal = 1.0f, float InDotReveal = -1.0f);
    void SetScanSequenceFrame(float InCornerLengthPixels, float InDotOpacity);

protected:
    virtual void NativePreConstruct() override;
    virtual void NativeConstruct() override;

    // --- BP가 Image 브러시를 설정한다. C++은 Image나 레이아웃 컨테이너를 만들지 않는다.
    UFUNCTION(BlueprintImplementableEvent, Category = "Corner Scan|Background")
    void OnBackgroundMaterialChanged(UMaterialInterface* Material);

    // --- 계산한 로컬 영역·연출 알파가 변경될 때만 호출한다. 배치·크기 적용은 BP 책임이다.
    UFUNCTION(BlueprintImplementableEvent, Category = "Corner Scan|Background")
    void OnBackgroundFrameChanged(FVector2D Position, FVector2D Size, FLinearColor Color);

    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry,
        const FSlateRect& CullingRect, FSlateWindowElementList& DrawElements, int32 LayerId,
        const FWidgetStyle& Style, bool bParentEnabled) const override;

private:
    friend class FTerTargetPresentationTest;
    friend class FTerCornerBackgroundBPTest;
    friend class FTerCornerTrackingTest;
    void PaintCornerScan(const FGeometry& Geometry, FSlateWindowElementList& DrawElements,
        int32 LayerId, const FLinearColor& Tint) const;
    void PaintInnerDots(const FGeometry& Geometry, FSlateWindowElementList& DrawElements,
        int32 LayerId, const FLinearColor& Tint) const;
    static FVector2D GetMarkerPerimeterPoint(double Distance, const FBox2D& Bounds);
    FBox2D GetCornerBounds(float Scale) const;
    FBox2D GetBackgroundBounds(float Scale) const;
    void UpdateBackgroundFrame();
    void UpdateTrackedBounds(const FBox2D& Bounds, FVector2D ViewSize, float DeltaTime);
    static FVector2D TrackVector(FVector2D Current, FVector2D Target, float ScreenUnit,
        float DeltaTime, float Speed, float DistanceGain, float MaxSpeed, float DeadZone);
    static float EvaluateScanProgress(const UCurveFloat* Curve, float Time, bool bEaseOut = false);

    UPROPERTY(Transient)
    FTerTargetCornerScanSettings CornerScan;

    FBox2D ScreenBounds = FBox2D(ForceInit); // 마커 위젯 로컬 좌표의 렌더박스
    bool bTrackingInitialized = false;
    FVector2D TrackingViewSize = FVector2D::ZeroVector;
    float ScanElapsed = 0.0f;
    float ScanEraseStart = 0.0f;
    float MarkerExpansion = 1.0f;
    float CornerReveal = 1.0f;
    float DotReveal = -1.0f;
    float CornerLengthPixels = -1.0f;
    float DotOpacity = 0.0f;
    float LineThickness = 2.0f;
    FLinearColor MarkerColor = FLinearColor::White;
    FMargin BackgroundPadding;
    FMargin CornerPadding;
    FMargin CornerInsetRatio;
    bool bMarkerVisible = false;
    bool bBackgroundFrameValid = false;
    FVector2D LastBackgroundPosition = FVector2D::ZeroVector;
    FVector2D LastBackgroundSize = FVector2D::ZeroVector;
    FLinearColor LastBackgroundColor = FLinearColor::Transparent;
    // --- 그리기마다 임시 배열을 만들지 않고 코너/점 좌표 버퍼를 재사용한다.
    mutable TArray<FVector2D> DrawPoints;
};
