#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "UI/Foundation/TerUIEffectTypes.h"
#include "UI/Foundation/TerUITextRevealExtension.h"
#include "TerUIEffectLibrary.generated.h"

class FSlateWindowElementList;
class UWidget;
struct FGeometry;
struct FSlateFontInfo;

// --- UI 공통 연출 계산과 BP 재생 진입점. 위젯 구성과 배치는 BP가 관리한다.
UCLASS()
class TERGAME_API UTerUIEffectLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()

public:
    // --- BP가 배치한 TextBlock을 복호화한다. 새 원문 설정 후 호출하며 완료 시 자동으로 멈춘다.
    UFUNCTION(BlueprintCallable, Category="UI|Effects|Text", meta=(DefaultToSelf="Host"))
    static void RevealWidgetText(UUserWidget* Host, UTextBlock* Text,
        const FTerUITextRevealSettings& Settings, float Delay = 0.0f);

    // --- 정규화 시간 0~1 → 진행도. 시작/끝은 고정하며 None은 선형 또는 기본 감속이다.
    UFUNCTION(BlueprintPure, Category="UI|Effects|Curve")
    static float EvaluateProgress(const UCurveFloat* Curve, float Time, bool bEaseOut = false);

    // --- 초 단위 시간 → 진행도. 시작 전 0, 0초 연출과 완료 후 1이다.
    UFUNCTION(BlueprintPure, Category="UI|Effects|Curve")
    static float EvaluateTimedProgress(const UCurveFloat* Curve, float Time, float Duration);

    // --- 부드러운 점멸 파형. 진행도 0/1에서 1이며 Count는 전체 점멸 횟수다.
    UFUNCTION(BlueprintPure, Category="UI|Effects|Blink")
    static float GetBlinkPulse(float Progress, int32 Count = 2);

    // --- 켜짐/꺼짐 점멸 파형. bStartVisible=false는 같은 파형의 밝기를 반전한다.
    UFUNCTION(BlueprintPure, Category="UI|Effects|Blink")
    static float GetToggleBlink(float Progress, int32 Count = 3, bool bStartVisible = true);

    // --- 같은 불투명도가 이어지는 점멸 구간에서는 위젯을 다시 갱신하지 않는다.
    static void ApplyOpacity(UWidget* Widget, float Opacity);

    // --- 생성 점멸 알파. 시작 전 0, 완료 후 1. 텍스트·Image·Border 등 RenderOpacity에 사용한다.
    UFUNCTION(BlueprintPure, Category="UI|Effects|Blink")
    static float GetTextAppearAlpha(float Age, float Duration, float BlinkInterval);

    // --- 생성/소멸이 공유하는 점멸 주기 보정. 호출자는 0초 연출을 먼저 처리한다.
    static float GetScanInfoBlinkPeriod(float Duration, float Interval);

    // --- 시드로 재현 가능한 행별 시차(초). 시드는 재생 시작 시 결정하고 재사용한다.
    UFUNCTION(BlueprintPure, Category="UI|Effects|Text")
    static float GetScanInfoRowDelay(int32 Row, int32 Seed, float Interval);

    // --- 유니코드 글자 경계를 유지하며 분리한다. 원문 변경 시 한 번 계산해 재사용한다.
    UFUNCTION(BlueprintPure, Category="UI|Effects|Text")
    static TArray<FString> SplitTextCharacters(const FString& Text);

    // --- 복원 순서/시점 0~1. 첫 글자는 30%부터 시작하며 시드가 같으면 순서가 같다.
    UFUNCTION(BlueprintPure, Category="UI|Effects|Text")
    static TArray<float> GetGlyphRestoreProgress(const TArray<FString>& Letters, int32 Seed);

    // --- 원문·문자 목록·시드가 바뀔 때만 호출한다. 반환 캐시는 위젯 BP 변수로 보관한다.
    UFUNCTION(BlueprintCallable, Category="UI|Effects|Text")
    static FTerUITextDecodeCache PrepareTextDecode(const FString& Text,
        const FString& Characters, int32 RevealSeed = 0);

    // --- 캐시를 사용해 현재 진행도의 문자열을 만든다. 완료 후 호출은 중단한다.
    UFUNCTION(BlueprintCallable, Category="UI|Effects|Text")
    static FString EvaluateTextDecode(const FTerUITextDecodeCache& Cache, float Progress);

    // --- 간단한 BP 복호화. 반복 갱신에는 아래 캐시 버전을 사용해 글자 분리를 반복하지 않는다.
    UFUNCTION(BlueprintCallable, Category="UI|Effects|Text")
    static FString MakeScrambledText(const FString& Text, float Progress,
        const FString& Characters, int32 RevealSeed = 0);

    static FString MakeScrambledText(const TArray<FString>& Glyphs,
        const TArray<float>& RestoreProgress, const TArray<FString>& RandomGlyphs, float Progress);

    // --- 점 확장 시작 기준 경과 시간(초). 완료 후 Expansion=1, Opacity=0이다.
    UFUNCTION(BlueprintPure, Category="UI|Effects|Corner Scan")
    static FTerUIInnerDotFrame EvaluateInnerDots(float Time, const FTerUIInnerDotSettings& Settings);

    // --- 마름모 네 꼭짓점 오프셋. 반경 비율에 상한을 두지 않아 바깥으로 확장할 수 있다.
    UFUNCTION(BlueprintCallable, Category="UI|Effects|Corner Scan")
    static void BuildDiamondDots(FVector2D Extent, TArray<FVector2D>& Points);

    // --- 타겟→꺾임→끝점 방향으로 그린 선의 현재 좌표. 출력 배열의 용량을 재사용한다.
    UFUNCTION(BlueprintCallable, Category="UI|Effects|Line")
    static void BuildLeaderLine(FVector2D Start, FVector2D Bend, FVector2D End,
        float Progress, TArray<FVector2D>& Points);

    // --- 시작점→꺾임→박스 측면 중앙. 시작점 쪽 측면에 붙고 ElbowLength는 측면 앞 수평 구간이다.
    UFUNCTION(BlueprintCallable, Category="UI|Effects|Line")
    static void BuildBoxLeaderLine(FVector2D Start, FVector2D BoxMin, FVector2D BoxMax,
        float ElbowLength, float Progress, TArray<FVector2D>& Points);

    // --- AA 선을 그린다. 길이가 없는 선(점 1개·모든 점 동일)과 두께 0 이하는 생략한다.
    //     Slate는 길이 0 선에 정점을 만들지 않아 빈 배치가 RHI check(NumIndices > 0)로 크래시한다.
    static void MakeStroke(FSlateWindowElementList& DrawElements, int32 Layer,
        const FGeometry& Geometry, const TArray<FVector2D>& Points, const FLinearColor& Color,
        float Thickness);

    // --- BuildBoxLeaderLine 결과를 그린다. Points는 호출자의 재사용 버퍼, 두께 0 이하는 생략한다.
    static void MakeBoxLeaderLine(FSlateWindowElementList& DrawElements, int32 Layer,
        const FGeometry& Geometry, FVector2D Start, FVector2D BoxMin, FVector2D BoxMax,
        float ElbowLength, float Progress, const FLinearColor& Color, float Thickness,
        TArray<FVector2D>& Points);

    // --- 모서리 0~3=좌상/우상/우하/좌하. Growth/Erase=0~1이며 시계방향으로 지운다.
    UFUNCTION(BlueprintCallable, Category="UI|Effects|Corner Scan")
    static void BuildCornerStroke(FVector2D Min, FVector2D Max, int32 Corner,
        float Length, float Growth, float Erase, TArray<FVector2D>& Points);

    // --- BuildCornerStroke 결과를 그린다. Points는 호출자의 재사용 버퍼, 두께 0 이하는 생략한다.
    static void MakeCornerStroke(FSlateWindowElementList& DrawElements, int32 Layer,
        const FGeometry& Geometry, FVector2D Min, FVector2D Max, int32 Corner, float Length,
        float Growth, float Erase, const FLinearColor& Color, float Thickness,
        TArray<FVector2D>& Points);

    static FVector2D GetMarkerPerimeterPoint(double Distance, const FBox2D& Bounds);

    // --- 내부 점 확장 시간(초). ㄱ자 생성보다 먼저 도착하도록 Grow Duration의 95% 이하로 제한한다.
    UFUNCTION(BlueprintPure, Category="UI|Effects|Corner Scan")
    static float GetCornerScanInnerExpandDuration(const FTerUICornerScanSettings& Settings);

    // --- 생성 연출 전체 시간(초). ㄱ자 확장과 내부 점 소멸이 모두 끝나는 시각이다.
    UFUNCTION(BlueprintPure, Category="UI|Effects|Corner Scan")
    static float GetCornerScanAppearDuration(const FTerUICornerScanSettings& Settings);

    // --- 코너스캔을 그린다. Elapsed는 생성 시작 기준 초. CornerErase는 모서리 0~3 소멸률(없으면 유지).
    //     CornerBounds는 ㄱ자·모서리 점, InnerBounds는 내부 마름모 기준 영역. Thickness는 화면 px.
    static void MakeCornerScan(FSlateWindowElementList& DrawElements, int32 Layer,
        const FGeometry& Geometry, const FBox2D& CornerBounds, const FBox2D& InnerBounds,
        const FTerUICornerScanSettings& Settings, float Elapsed, const FLinearColor& Color,
        float Thickness, TArray<FVector2D>& Points, const float* CornerErase = nullptr);

    // --- 한 줄 텍스트를 단어 단위로 그린다. 공백 글리프를 제출하지 않아 Slate 빈 배치 크래시를 피한다.
    //     직접 MakeText에 공백이 있는 문자열을 넘기는 대신 사용한다. Position은 Geometry 로컬 좌상단이다.
    static void MakeSpacedText(FSlateWindowElementList& DrawElements, int32 Layer,
        const FGeometry& Geometry, FVector2D Position, const FString& Text,
        const FSlateFontInfo& Font, const FLinearColor& Color);
};
