#pragma once

#include "CoreMinimal.h"
#include "TerUIEffectTypes.generated.h"

class UTextBlock;
class UWidget;
class UCurveFloat;
class FSlateTextLayout;

// --- 기존 이름은 호환성을 위해 유지하며, 타겟과 인벤토리가 공통으로 사용하는 표시 캐시다.
// --- 한 행의 원문·시드·글자 캐시. 리드라인과 스캔 정보는 독립된 복원 시계를 사용한다.
USTRUCT()
struct FTerTargetTextLine
{
    GENERATED_BODY()

    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> Widget;

    UPROPERTY(Transient)
    FText FinalText;

    int32 Row = 0;
    bool bMarkerText = false;
    int32 RevealSeed = 0;
    // --- 원문과 시드가 바뀔 때만 글자 경계와 복원 순서를 다시 계산한다.
    TArray<FString> OriginalGlyphs;
    TArray<float> RestoreProgress;
    int32 CachedRestoreSeed = INDEX_NONE;
    // --- Tick에서 만든 표시 글자를 Paint에서도 재사용한다.
    FString DisplayText;
    TArray<FString> DisplayGlyphs;
    TArray<float> GlyphAlphas;
    TSharedPtr<FSlateTextLayout> GlyphLayout;
    float PaintAlpha = 1.0f;
    // --- 최종 원문과 글자 점멸 완료는 새 원문 또는 reveal 재시작 때만 무효화한다.
    bool bFinalTextApplied = false;
    bool bGlyphAnimationComplete = false;
};

// --- 스캔 정보 이미지·보더의 원래 색상과 연결된 행을 보관한다.
USTRUCT()
struct FTerTargetScanVisual
{
    GENERATED_BODY()

    UPROPERTY(Transient)
    TObjectPtr<UWidget> Widget;

    FLinearColor BaseColor = FLinearColor::White;
    int32 Row = 0;
};

// --- 점의 확장 → 점멸 → 소멸 설정. 시간은 호출자가 전달하므로 일시정지 정책과 독립적이다.
USTRUCT(BlueprintType)
struct TERGAME_API FTerUIInnerDotSettings
{
    GENERATED_BODY()

    // --- 중심에서 도착 반경까지 확장하는 시간(초). 0이면 즉시 도착한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inner Dot", meta=(ClampMin="0", Units="s"))
    float ExpandDuration = 0.15f;

    // --- 확장 완료 후 점멸하는 시간(초). 0이면 바로 소멸 구간으로 넘어간다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inner Dot", meta=(ClampMin="0", Units="s"))
    float BlinkDuration = 0.12f;

    // --- 점멸 후 불투명도가 0이 되는 시간(초). 0이면 즉시 사라진다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inner Dot", meta=(ClampMin="0", Units="s"))
    float FadeDuration = 0.08f;

    // --- 기본 점멸의 한 주기(초). BlinkCurve가 있으면 해당 커브를 사용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inner Dot", meta=(ClampMin="0.01", Units="s"))
    float BlinkInterval = 0.06f;

    // --- 정규화 확장 시간 → 진행도. None이면 기본 감속 커브를 사용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inner Dot")
    TObjectPtr<UCurveFloat> ExpansionCurve;

    // --- 정규화 점멸 시간 → 알파. None이면 일정 주기로 점멸한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inner Dot")
    TObjectPtr<UCurveFloat> BlinkCurve;

    // --- 정규화 소멸 시간 → 소멸률. 최종 알파는 1에서 이 값을 뺀다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inner Dot")
    TObjectPtr<UCurveFloat> FadeCurve;
};

// --- BP가 실제 점/위젯에 적용할 진행도와 알파. 레이아웃이나 위젯 생성은 포함하지 않는다.
USTRUCT(BlueprintType)
struct TERGAME_API FTerUIInnerDotFrame
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category="Inner Dot")
    float Expansion = 0.0f;

    UPROPERTY(BlueprintReadOnly, Category="Inner Dot")
    float Opacity = 1.0f;
};

// --- 코너스캔 생성 연출: 점 생성 → ㄱ자 확장 → 내부 점 확장·점멸·소멸. 소멸(Erase)은 호출자가 관리한다.
//     길이·크기는 화면 px이며 그리는 위젯의 DPI 배율로 로컬 단위로 바뀐다.
USTRUCT(BlueprintType)
struct TERGAME_API FTerUICornerScanSettings
{
    GENERATED_BODY()

    // --- 외부 모서리 점과 내부 마름모 점의 한 변 길이(px).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Corner Scan|Dot Appearance",
        meta=(ClampMin="0"))
    float DotSize = 3.0f;

    // --- 내부 마름모의 최초 반경 비율. 1은 코너 영역 변 중앙, 1 초과는 영역 바깥이다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Corner Scan|Dot Appearance",
        meta=(ClampMin="0"))
    float InnerStartRatio = 0.25f;

    // --- 내부 점의 도착 반경 비율. 1은 테두리, 1.2는 중심 기준 반경의 120% 위치다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Corner Scan|Dot Appearance",
        meta=(ClampMin="0"))
    float InnerEndRatio = 1.0f;

    // --- 모서리 점만 보여주는 시간(초). 이후 ㄱ자 확장과 내부 점 확장이 함께 시작된다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Corner Scan|Dot Animation",
        meta=(ClampMin="0", Units="s"))
    float DotDuration = 0.04f;

    // --- 최초 점 생성의 불투명도. X=Dot Duration의 시간 0~1, Y=불투명도 0~1. None은 1.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Corner Scan|Dot Animation")
    TObjectPtr<UCurveFloat> DotOpacityCurve;

    // --- 내부 점 확장 시간(초). Grow Duration의 95% 이하로 제한한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Corner Scan|Dot Animation",
        meta=(ClampMin="0", Units="s"))
    float InnerExpandDuration = 0.15f;

    // --- 내부 점의 확장 진행률. X=확장 시간 0~1, Y=진행률 0~1. None은 기본 감속.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Corner Scan|Dot Animation")
    TObjectPtr<UCurveFloat> InnerExpansionCurve;

    // --- 도착한 내부 점이 깜빡이는 시간(초).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Corner Scan|Dot Animation",
        meta=(ClampMin="0", Units="s"))
    float InnerBlinkDuration = 0.12f;

    // --- 내부 점 깜빡임의 한 주기(초). Inner Blink Curve가 있으면 커브를 사용한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Corner Scan|Dot Animation",
        meta=(ClampMin="0.01", Units="s"))
    float BlinkInterval = 0.06f;

    // --- 내부 점 점멸 불투명도. X=점멸 구간 전체 시간 0~1, Y=불투명도 0~1.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Corner Scan|Dot Animation")
    TObjectPtr<UCurveFloat> InnerBlinkCurve;

    // --- 내부 점이 사라지는 시간(초).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Corner Scan|Dot Animation",
        meta=(ClampMin="0", Units="s"))
    float InnerFadeDuration = 0.08f;

    // --- 내부 점 소멸 진행률. X=페이드 시간 0~1, Y=소멸률 0~1. 불투명도는 1-Y.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Corner Scan|Dot Animation")
    TObjectPtr<UCurveFloat> InnerFadeCurve;

    // --- 외부 ㄱ자 각 변의 길이(px). 작은 영역에서는 짧은 변의 절반 이하로 제한한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Corner Scan|Corner Appearance",
        meta=(ClampMin="0"))
    float CornerLength = 14.0f;

    // --- 외부 ㄱ자 생성 시간(초). 네 모서리가 동시에 자란다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Corner Scan|Corner Animation",
        meta=(ClampMin="0.01", Units="s"))
    float GrowDuration = 0.25f;

    // --- 외부 ㄱ자 생성 진행률. X=단계 시간 0~1, Y=진행률 0~1. None은 기본 감속.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Corner Scan|Corner Animation",
        meta=(DisplayName="Outer Growth Curve"))
    TObjectPtr<UCurveFloat> GrowthCurve;
};

// --- BP에서 원문/문자 목록/시드 변경 시 준비하고 매 셔플 시각에 재사용하는 복호화 캐시.
USTRUCT(BlueprintType)
struct TERGAME_API FTerUITextDecodeCache
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category="Text Decode")
    TArray<FString> Glyphs;

    UPROPERTY(BlueprintReadOnly, Category="Text Decode")
    TArray<FString> RandomGlyphs;

    UPROPERTY(BlueprintReadOnly, Category="Text Decode")
    TArray<float> RestoreProgress;
};
