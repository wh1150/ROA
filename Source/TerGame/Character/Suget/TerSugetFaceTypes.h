#pragma once

#include "CoreMinimal.h"
#include "TerSugetEyeContour.h"
#include "TerSugetFaceTypes.generated.h"

// --- 화면 좌우 기준으로 변경할 눈을 선택한다.
UENUM(BlueprintType)
enum class ETerSugetFaceEye : uint8
{
    Both,
    Left,
    Right
};

// --- 정면 복귀, 대상 추적, 직접 방향, 모임/벌어짐과 지정 시각 방향.
UENUM(BlueprintType)
enum class ETerSugetGazeMode : uint8
{
    Default,
    TrackTarget,
    Direct,
    Converge,
    Diverge,
    ClockDirection
};

// --- BP 시선 요청. 형태/색상 대신 눈 중심의 상대 이동만 지정한다.
USTRUCT(BlueprintType)
struct TERGAME_API FTerSugetGazeRequest
{
    GENERATED_BODY()

    // --- BP: Default는 현재 표정을 유지하며 정면으로 복귀한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gaze")
    ETerSugetGazeMode Mode = ETerSugetGazeMode::Default;

    // --- BP: 직접 방향. X는 오른쪽, Y는 아래. 길이가 1을 넘으면 정규화한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gaze",
        meta = (EditCondition = "Mode == ETerSugetGazeMode::Direct"))
    FVector2D Direction = FVector2D::ZeroVector;

    // --- BP: 지정 시각. 0/12는 위, 3은 오른쪽, 6은 아래, 9는 왼쪽이다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gaze",
        meta = (EditCondition = "Mode == ETerSugetGazeMode::ClockDirection"))
    float ClockHour = 3.0f;

    // --- BP: 최대 이동 범위에 대한 비율. 0은 정면, 1은 설정된 최대 거리다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gaze",
        meta = (ClampMin = "0", ClampMax = "1"))
    float Distance = 1.0f;

    // --- BP: 추적 대상. 사라지면 선택한 눈만 부드럽게 정면으로 복귀한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gaze",
        meta = (EditCondition = "Mode == ETerSugetGazeMode::TrackTarget"))
    TObjectPtr<AActor> Target;
};

// --- 포즈에 저장할 눈 윤곽·배치·색상. 시선 오프셋과 도착 바운스는 이 구조체에 저장하지 않는다.
USTRUCT(BlueprintType)
struct TERGAME_API FTerSugetEyeSettings
{
    GENERATED_BODY()

    FTerSugetEyeSettings() : ContourPoints(UTerSugetEyeContour::MakeDefaultPoints()) {}

    // --- BP: 아틀라스 칸 번호. 왼쪽 위가 0이며 오른쪽, 다음 행 순서로 센다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Eye|Atlas", meta = (ClampMin = "0"))
    int32 AtlasFrame = 0;

    // --- BP: 눈 모양은 항상 고정 8점 윤곽이다. 윤곽 포즈는 번호 0~7의 위치와 핸들을 저장한다.
    UPROPERTY(EditAnywhere, EditFixedSize, BlueprintReadWrite, Category = "Eye|Contour")
    TArray<FTerSugetContourPoint> ContourPoints;

    // --- BP: U는 오른쪽, V는 아래쪽으로 증가한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Eye")
    FVector2D Center = FVector2D(0.28125, 0.5);

    // --- BP: 눈의 전체 폭/높이의 절반. 0보다 큰 값으로 적용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Eye", meta = (ClampMin = "0.0001"))
    FVector2D HalfSize = FVector2D(0.09375, 0.125);

    // --- BP: 화면 기준 시계 방향 회전각.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Eye", meta = (Units = "deg"))
    float Rotation = 0.0f;

    // --- BP: 눈의 발광 색상. 밝기는 Emission으로 별도 조절한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Eye")
    FLinearColor Color = FLinearColor(0.1f, 0.8f, 1.0f);

    // --- BP: 발광 배수. 색상과 별도로 조절한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Eye", meta = (ClampMin = "0"))
    float Emission = 1.0f;

    // --- 이전 에셋 역직렬화용 보관값. 컨투어 렌더/보간/Details에서는 사용하지 않는다.
    UPROPERTY(meta = (DeprecatedProperty))
    float CornerRadius = 0.046875f;

    UPROPERTY(meta = (DeprecatedProperty))
    float OvalBlend = 0.0f;

    UPROPERTY(meta = (DeprecatedProperty))
    float TopTaper = 0.0f;

    UPROPERTY(meta = (DeprecatedProperty))
    float BottomTaper = 0.0f;

    UPROPERTY(meta = (DeprecatedProperty))
    float CurveBlend = 0.0f;

    UPROPERTY(meta = (DeprecatedProperty))
    float CurveBend = 0.6f;

    UPROPERTY(meta = (DeprecatedProperty))
    float CurveThickness = 0.25f;

    UPROPERTY(meta = (DeprecatedProperty))
    float UpperLidHeight = -1.0f;

    UPROPERTY(meta = (DeprecatedProperty))
    float UpperLidTilt = 0.0f;

    UPROPERTY(meta = (DeprecatedProperty))
    float UpperLidCurve = 0.0f;

    UPROPERTY(meta = (DeprecatedProperty))
    float LowerLidHeight = 1.0f;

    UPROPERTY(meta = (DeprecatedProperty))
    float LowerLidTilt = 0.0f;

    UPROPERTY(meta = (DeprecatedProperty))
    float LowerLidCurve = 0.0f;
};

// --- 이름 하나로 함께 저장하고 적용하는 좌우 눈 설정.
USTRUCT(BlueprintType)
struct TERGAME_API FTerSugetFacePreset
{
    GENERATED_BODY()

    FTerSugetFacePreset() { RightEye.Center.X = 0.71875; }

    // --- BP: 프리셋의 화면 왼쪽 눈 설정. 위치와 색상도 함께 저장한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Face|Eyes")
    FTerSugetEyeSettings LeftEye;

    // --- BP: 프리셋의 화면 오른쪽 눈 설정. 왼쪽과 독립적으로 편집한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Face|Eyes")
    FTerSugetEyeSettings RightEye;
};

// --- BP: 깜빡임의 1~6단계 포즈 이름. 형태만 일시적으로 사용하며 현재 표정과 원본은 유지한다.
USTRUCT(BlueprintType)
struct TERGAME_API FTerSugetBlinkPoses
{
    GENERATED_BODY()

    // --- BP: 1. 크기와 위치의 상대 변환 기준이며 열린 프레임은 현재 표정을 사용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (GetOptions = "GetExpressionPresetNames"))
    FName Open = TEXT("Blink_Basic_1");

    // --- BP: 2. 아래가 넓은 닫힘 물방울.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (GetOptions = "GetExpressionPresetNames"))
    FName ClosingDrop = TEXT("Blink_ClosingDrop_2");

    // --- BP: 3. 낮고 가로로 넓은 닫힌 눈.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (GetOptions = "GetExpressionPresetNames"))
    FName Closed = TEXT("Blink_Closed_3");

    // --- BP: 4. 열리기 시작하는 둥근 봉우리.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (GetOptions = "GetExpressionPresetNames"))
    FName OpeningMound = TEXT("Blink_OpeningMound_4");

    // --- BP: 5. 위로 늘어나는 가느다란 물방울.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (GetOptions = "GetExpressionPresetNames"))
    FName OpeningDrop = TEXT("Blink_OpeningDrop_5");

    // --- BP: 6. 현재 표정으로 복귀하기 전 세로 타원.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (GetOptions = "GetExpressionPresetNames"))
    FName Oval = TEXT("Blink_Oval_6");
};
