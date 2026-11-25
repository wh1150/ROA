#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TerPcbTraceWidget.generated.h"

// --- 시작·끝 점을 정하는 좌표 기준.
UENUM(BlueprintType)
enum class ETerPcbPointSpace : uint8
{
    Normalized UMETA(DisplayName="Normalized (위젯 크기 기준 0~1)"),
    Pixels UMETA(DisplayName="Pixels (위젯 왼쪽 위 기준 Slate 단위)")
};

// --- 곧은 구간이 놓이는 방향. Auto는 두 점 사이 가로·세로 중 긴 쪽이다.
UENUM(BlueprintType)
enum class ETerPcbPrimaryAxis : uint8
{
    Auto UMETA(DisplayName="Auto (긴 쪽)"),
    Horizontal UMETA(DisplayName="Horizontal (가로)"),
    Vertical UMETA(DisplayName="Vertical (세로)")
};

// --- 꺾이는 모서리 처리.
UENUM(BlueprintType)
enum class ETerPcbCornerStyle : uint8
{
    Sharp UMETA(DisplayName="Sharp (뾰족)"),
    Chamfer UMETA(DisplayName="Chamfer (깎기)"),
    Round UMETA(DisplayName="Round (둥글게)")
};

// --- 핀 모양.
UENUM(BlueprintType)
enum class ETerPcbPinShape : uint8
{
    None UMETA(DisplayName="None (없음)"),
    Ring UMETA(DisplayName="Ring (고리)"),
    Disc UMETA(DisplayName="Disc (원판)"),
    Square UMETA(DisplayName="Square (사각 패드)"),
    Diamond UMETA(DisplayName="Diamond (마름모)")
};

// --- 버스(평행 가닥)를 기준 경로의 어느 쪽에 둘지.
UENUM(BlueprintType)
enum class ETerPcbLaneAlign : uint8
{
    Center UMETA(DisplayName="Center (가운데 정렬)"),
    Left UMETA(DisplayName="Left (진행 방향 왼쪽)"),
    Right UMETA(DisplayName="Right (진행 방향 오른쪽)")
};

// --- 핀 하나의 모양.
USTRUCT(BlueprintType)
struct FTerPcbPinStyle
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PCB Pin")
    ETerPcbPinShape Shape = ETerPcbPinShape::Ring;

    // --- 핀 지름(Slate 단위).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PCB Pin", meta=(ClampMin="0"))
    float Size = 8.0f;

    // --- 고리 구멍 지름 / 핀 지름(Ring에만 쓴다).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PCB Pin", meta=(ClampMin="0", ClampMax="0.95"))
    float HoleRatio = 0.45f;

    // --- 켜면 선 색을 쓰고, 끄면 아래 Color를 쓴다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PCB Pin")
    bool bUseLineColor = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PCB Pin", meta=(EditCondition="!bUseLineColor"))
    FLinearColor Color = FLinearColor::White;
};

// --- 두 점을 PCB 배선처럼 꺾인 선으로 잇는다. 위젯 영역 안에 직접 그리며 디자이너에서도 보인다.
// --- 곧은 구간(주 방향)과 사선 구간(Bend Angle)이 번갈아 오고, 사선 구간들이 두 점의 옆 방향 차이를 나눠 맡는다.
UCLASS(Blueprintable)
class TERGAME_API UTerPcbTraceWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    // ===== 1. 점 ====================================================================================
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PCB Trace|1. Points")
    ETerPcbPointSpace PointSpace = ETerPcbPointSpace::Normalized;

    // --- 시작 점(왼쪽 끝)과 끝 점(오른쪽 끝). Normalized면 위젯 크기 기준 비율이다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PCB Trace|1. Points")
    FVector2D StartPoint = FVector2D(0.0f, 1.0f);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PCB Trace|1. Points")
    FVector2D EndPoint = FVector2D(1.0f, 0.0f);

    // --- 시작·끝에서 선을 이만큼(Slate 단위) 떼고 그린다. 핀은 원래 점에 그대로 둔다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PCB Trace|1. Points", meta=(ClampMin="0"))
    float StartInset = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PCB Trace|1. Points", meta=(ClampMin="0"))
    float EndInset = 0.0f;

    // ===== 2. 모양 ==================================================================================
    // --- 꺾이는 횟수. 0이면 두 점을 곧게 잇는다. 2가 곧은-사선-곧은 기본 PCB 모양이다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PCB Trace|2. Shape", meta=(ClampMin="0", ClampMax="8"))
    int32 BendCount = 2;

    // --- 사선 구간이 주 방향과 이루는 각도(도). 45가 PCB 기본, 90이면 직각으로 꺾인다.
    // --- 두 점 사이가 좁아 이 각도로 다 못 가면 그 구간만 더 가파르게 꺾는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PCB Trace|2. Shape", meta=(ClampMin="5", ClampMax="90", Units="deg"))
    float BendAngle = 45.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PCB Trace|2. Shape")
    ETerPcbPrimaryAxis PrimaryAxis = ETerPcbPrimaryAxis::Auto;

    // --- 켜면 사선부터 시작한다(사선-곧은-사선…). 끄면 곧은 구간부터.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PCB Trace|2. Shape")
    bool bStartWithDiagonal = false;

    // --- 곧은 구간 길이를 앞·뒤 어느 쪽에 몰지(0 = 꺾임이 시작 점 쪽, 0.5 = 고르게, 1 = 끝 점 쪽).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PCB Trace|2. Shape", meta=(ClampMin="0", ClampMax="1"))
    float BendBias = 0.5f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PCB Trace|2. Shape")
    ETerPcbCornerStyle CornerStyle = ETerPcbCornerStyle::Sharp;

    // --- 깎기·둥글게 크기(Slate 단위). 구간 길이의 절반을 넘지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PCB Trace|2. Shape", meta=(ClampMin="0", EditCondition="CornerStyle != ETerPcbCornerStyle::Sharp"))
    float CornerSize = 6.0f;

    // ===== 3. 스타일 ================================================================================
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PCB Trace|3. Style")
    FLinearColor Color = FLinearColor(0.3f, 0.85f, 1.0f, 1.0f);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PCB Trace|3. Style", meta=(ClampMin="0.5"))
    float Thickness = 2.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PCB Trace|3. Style")
    bool bAntialias = true;

    // --- 점선. 길이·간격은 Slate 단위.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PCB Trace|3. Style")
    bool bDashed = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PCB Trace|3. Style", meta=(ClampMin="1", EditCondition="bDashed"))
    float DashLength = 8.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PCB Trace|3. Style", meta=(ClampMin="0", EditCondition="bDashed"))
    float DashGap = 4.0f;

    // --- 빛 번짐: 선 아래에 넓고 옅은 선을 깐다. 두께 0이면 그리지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PCB Trace|3. Style", meta=(ClampMin="0"))
    float GlowThickness = 0.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PCB Trace|3. Style")
    FLinearColor GlowColor = FLinearColor(0.3f, 0.85f, 1.0f, 0.25f);

    // ===== 4. 핀 ====================================================================================
    // --- 시작 점(왼쪽 끝) 핀.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PCB Trace|4. Pins")
    bool bStartPin = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PCB Trace|4. Pins", meta=(EditCondition="bStartPin"))
    FTerPcbPinStyle StartPin;

    // --- 끝 점(오른쪽 끝) 핀.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PCB Trace|4. Pins")
    bool bEndPin = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PCB Trace|4. Pins", meta=(EditCondition="bEndPin"))
    FTerPcbPinStyle EndPin;

    // --- 켜면 선을 핀 테두리에서 끊는다(핀 안으로 선이 들어가지 않는다).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PCB Trace|4. Pins")
    bool bTrimLineAtPins = true;

    // --- 꺾이는 곳마다 비아(핀)를 둔다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PCB Trace|4. Pins")
    bool bBendVias = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PCB Trace|4. Pins", meta=(EditCondition="bBendVias"))
    FTerPcbPinStyle BendVia;

    // ===== 5. 버스(평행 가닥) =======================================================================
    // --- 같은 경로를 나란히 따라가는 가닥 수. 1이면 한 줄이다. 핀은 가닥마다 붙는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PCB Trace|5. Bus", meta=(ClampMin="1", ClampMax="16"))
    int32 LaneCount = 1;

    // --- 가닥 중심 사이 간격(Slate 단위).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PCB Trace|5. Bus", meta=(ClampMin="0"))
    float LaneSpacing = 6.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="PCB Trace|5. Bus")
    ETerPcbLaneAlign LaneAlign = ETerPcbLaneAlign::Center;

    // ===== 6. 진행 ==================================================================================
    // --- 시작 점부터 그릴 비율(0~1). 선이 뻗는 연출에 쓴다. 끝 핀은 1에 닿았을 때 나타난다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, BlueprintSetter=SetReveal, Category="PCB Trace|6. Reveal", meta=(ClampMin="0", ClampMax="1"))
    float Reveal = 1.0f;

    UFUNCTION(BlueprintSetter, Category="PCB Trace")
    void SetReveal(float InReveal);

    // --- 시작·끝 점을 바꾼다(Point Space 기준).
    UFUNCTION(BlueprintCallable, Category="PCB Trace")
    void SetPoints(FVector2D InStart, FVector2D InEnd);

    // --- 색과 두께를 바꾼다.
    UFUNCTION(BlueprintCallable, Category="PCB Trace")
    void SetLineStyle(FLinearColor InColor, float InThickness);

protected:
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
        const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId,
        const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
    // --- 두 점(로컬 좌표) 사이의 꺾인 경로(모서리 처리 전).
    void BuildPath(const FVector2D& Start, const FVector2D& End, TArray<FVector2D>& OutPoints) const;
    // --- 꺾임 모서리를 깎거나 둥글게 한다.
    void ApplyCorners(const TArray<FVector2D>& InPoints, TArray<FVector2D>& OutPoints) const;
    void DrawPolyline(FSlateWindowElementList& OutDrawElements, int32 LayerId, const FGeometry& Geometry,
        const TArray<FVector2D>& Points, const FLinearColor& InColor, float InThickness) const;
    void DrawPin(FSlateWindowElementList& OutDrawElements, int32 LayerId, const FGeometry& Geometry,
        const FVector2D& Center, const FTerPcbPinStyle& Pin, const FLinearColor& LineColor) const;

    // --- Paint에서 재사용하는 점 버퍼.
    mutable TArray<FVector2D> PathPoints;
    mutable TArray<FVector2D> CornerPoints;
    mutable TArray<FVector2D> LanePoints;
    mutable TArray<FVector2D> DrawPoints;
    mutable TArray<FVector2D> ShapePoints;
};
