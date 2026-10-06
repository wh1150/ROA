#pragma once

#include "CoreMinimal.h"
#include "TerSugetFaceTypes.generated.h"

// --- 화면 좌우 기준으로 변경할 눈을 선택한다.
UENUM(BlueprintType)
enum class ETerSugetFaceEye : uint8
{
    Both,
    Left,
    Right
};

// --- 화면 좌우 기준 눈 설정. 중심과 크기는 바이저 UV0 단위다.
USTRUCT(BlueprintType)
struct TERGAME_API FTerSugetEyeSettings
{
    GENERATED_BODY()

    // --- BP: U는 오른쪽, V는 아래쪽으로 증가한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eye")
    FVector2D Center = FVector2D(0.28125, 0.5);

    // --- BP: 눈의 전체 폭/높이의 절반. 0보다 큰 값으로 적용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eye", meta=(ClampMin="0.0001"))
    FVector2D HalfSize = FVector2D(0.09375, 0.125);

    // --- BP: 화면 기준 시계 방향 회전각.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eye", meta=(Units="deg"))
    float Rotation = 0.0f;

    // --- BP: UV의 V축 단위 반경. 눈의 반크기를 초과하지 않게 제한한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eye", meta=(ClampMin="0"))
    float CornerRadius = 0.046875f;

    // --- BP: 0은 둥근 네모, 1은 타원. 거리값을 보간하여 윤곽 하나를 유지한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eye|Shape",
        meta=(ClampMin="0", ClampMax="1"))
    float OvalBlend = 0.0f;

    // --- BP: 위쪽 폭을 좁히는 정도. 0은 원래 폭, 0.95는 가느다란 물방울 끝이다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eye|Shape",
        meta=(ClampMin="0", ClampMax="0.95"))
    float TopTaper = 0.0f;

    // --- BP: 아래쪽 폭을 좁히는 정도. Top Taper와 독립적으로 적용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eye|Shape",
        meta=(ClampMin="0", ClampMax="0.95"))
    float BottomTaper = 0.0f;

    // --- BP: 기본 윤곽에서 초승달로 변형하는 정도. 0은 기본 윤곽, 1은 곡선 눈이다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eye|Curve",
        meta=(ClampMin="0", ClampMax="1"))
    float CurveBlend = 0.0f;

    // --- BP: 양수는 웃는 위쪽 봉우리, 음수는 처진 아래쪽 곡선. 눈 반높이 기준이다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eye|Curve",
        meta=(ClampMin="-1", ClampMax="1"))
    float CurveBend = 0.6f;

    // --- BP: 곡선 중앙의 반두께. 눈 반높이 기준이며 양끝으로 갈수록 부드럽게 얇아진다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eye|Curve",
        meta=(ClampMin="0.02", ClampMax="1"))
    float CurveThickness = 0.25f;

    // --- BP: 윗눈꺼풀의 높이. -1은 눈의 윗끝, 1은 아랫끝. 기본 -1은 자르지 않는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eye|Lid",
        meta=(ClampMin="-1", ClampMax="1"))
    float UpperLidHeight = -1.0f;

    // --- BP: 윗눈꺼풀 기울기. 양수는 화면 오른쪽으로 내려가며 좌우 눈에 반대로 줄 수 있다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eye|Lid",
        meta=(ClampMin="-1", ClampMax="1"))
    float UpperLidTilt = 0.0f;

    // --- BP: 윗눈꺼풀 중앙의 처짐. 양수는 중앙을 아래로, 음수는 위로 휘게 한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eye|Lid",
        meta=(ClampMin="-1", ClampMax="1"))
    float UpperLidCurve = 0.0f;

    // --- BP: 아랫눈꺼풀 높이. 1은 아랫끝으로 자르지 않으며 -1 쪽으로 올리면 눈이 닫힌다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eye|Lid",
        meta=(ClampMin="-1", ClampMax="1"))
    float LowerLidHeight = 1.0f;

    // --- BP: 아랫눈꺼풀 기울기. 양수는 화면 오른쪽으로 내려간다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eye|Lid",
        meta=(ClampMin="-1", ClampMax="1"))
    float LowerLidTilt = 0.0f;

    // --- BP: 아랫눈꺼풀 중앙의 휘어짐. 양수는 아래로, 음수는 위로 휘게 한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eye|Lid",
        meta=(ClampMin="-1", ClampMax="1"))
    float LowerLidCurve = 0.0f;

    // --- BP: 눈의 발광 색상. 밝기는 Emission으로 별도 조절한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eye")
    FLinearColor Color = FLinearColor(0.1f, 0.8f, 1.0f);

    // --- BP: 발광 배수. 색상과 별도로 조절한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Eye", meta=(ClampMin="0"))
    float Emission = 1.0f;
};

// --- 이름 하나로 함께 저장하고 적용하는 좌우 눈 설정.
USTRUCT(BlueprintType)
struct TERGAME_API FTerSugetFacePreset
{
    GENERATED_BODY()

    FTerSugetFacePreset()
    {
        RightEye.Center.X = 0.71875;
    }

    // --- BP: 프리셋의 화면 왼쪽 눈 설정. 위치와 색상도 함께 저장한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face|Eyes")
    FTerSugetEyeSettings LeftEye;

    // --- BP: 프리셋의 화면 오른쪽 눈 설정. 왼쪽과 독립적으로 편집한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Face|Eyes")
    FTerSugetEyeSettings RightEye;
};

// --- BP: 기존 표정 목록에서 깜빡임의 A~F 형태를 선택한다. 원본 프리셋은 수정하지 않는다.
USTRUCT(BlueprintType)
struct TERGAME_API FTerSugetBlinkPoses
{
    GENERATED_BODY()

    // --- BP: A. 크기와 위치의 상대 변환 기준이며 열린 프레임은 현재 표정을 사용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(GetOptions="GetExpressionPresetNames"))
    FName Open = TEXT("A_Basic");

    // --- BP: B. 아래가 넓은 닫힘 물방울.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(GetOptions="GetExpressionPresetNames"))
    FName ClosingDrop = TEXT("B_ClosingDrop");

    // --- BP: C. 낮고 가로로 넓은 닫힌 눈.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(GetOptions="GetExpressionPresetNames"))
    FName Closed = TEXT("C_Closed");

    // --- BP: D. 열리기 시작하는 둥근 봉우리.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(GetOptions="GetExpressionPresetNames"))
    FName OpeningMound = TEXT("D_OpeningMound");

    // --- BP: E. 위로 늘어나는 가느다란 물방울.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(GetOptions="GetExpressionPresetNames"))
    FName OpeningDrop = TEXT("E_OpeningDrop");

    // --- BP: F. 현재 표정으로 복귀하기 전 세로 타원.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(GetOptions="GetExpressionPresetNames"))
    FName Oval = TEXT("F_Oval");
};
