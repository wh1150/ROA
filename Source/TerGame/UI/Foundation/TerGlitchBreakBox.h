#pragma once

#include "CoreMinimal.h"
#include "Components/RetainerBox.h"
#include "Containers/Ticker.h"
#include "TerGlitchBreakBox.generated.h"

class UProgressBar;

// --- 감싼 위젯이 깨질 때 마지막 모습을 한 장 찍어 디지털 글리치로 지우는 래퍼.
// --- 평소에는 Retain을 끄고 자식을 그대로 그린다. PlayBreak 동안만 렌더 타깃과 Effect Material을 사용한다.
UCLASS(meta = (DisplayName = "Ter Glitch Break Box"))
class TERGAME_API UTerGlitchBreakBox : public URetainerBox
{
    GENERATED_BODY()

public:
    UTerGlitchBreakBox(const FObjectInitializer& ObjectInitializer);

    // --- 시작 시 흰색 플래시 구간을 넣는다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glitch Break")
    bool bEnableFlash = true;

    // --- 글리치 구간에서 가로 띠를 좌우로 어긋나게 한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glitch Break")
    bool bEnableSlice = true;

    // --- 마지막에 브라운관처럼 선으로 접혀 꺼진다. 끄면 글리치가 심해지며 사라진다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glitch Break")
    bool bEnableCRTOff = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glitch Break",
        meta = (ClampMin = "0.01", Units = "s", EditCondition = "bEnableFlash"))
    float FlashDuration = 0.08f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glitch Break", meta = (ClampMin = "0.01", Units = "s"))
    float GlitchDuration = 0.32f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glitch Break",
        meta = (ClampMin = "0.01", Units = "s", EditCondition = "bEnableCRTOff"))
    float CRTOffDuration = 0.25f;

    // --- RGB 분리·흔들림·슬라이스 폭 배율.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glitch Break", meta = (ClampMin = "0"))
    float GlitchIntensity = 1.0f;

    // --- 연출이 끝난 뒤 내용을 숨긴다. ResetBreak가 원래 불투명도로 되돌린다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Glitch Break")
    bool bHideContentAfterBreak = true;

    // --- 현재 모습을 고정하고 연출을 시작한다. 이미 재생 중이거나 끝난 상태면 무시한다.
    UFUNCTION(BlueprintCallable, Category = "Glitch Break")
    void PlayBreak();

    // --- 연출을 중단하고 자식을 다시 그대로 그린다.
    UFUNCTION(BlueprintCallable, Category = "Glitch Break")
    void ResetBreak();

    // --- 재생 중이거나 재생 후 숨김 상태이면 true.
    UFUNCTION(BlueprintPure, Category = "Glitch Break")
    bool IsBroken() const { return bBroken; }

    bool IsBreakPlaying() const { return TickerHandle.IsValid(); }

    UFUNCTION(BlueprintPure, Category = "Glitch Break")
    float GetBreakTotalDuration() const;

    // --- Widget의 가장 가까운 상위 Glitch Break Box. 없으면 nullptr.
    UFUNCTION(BlueprintPure, Category = "Glitch Break")
    static UTerGlitchBreakBox* FindGlitchBreakBox(const UWidget* Widget);

    // --- 상위 박스를 고려해 ProgressBar 비율을 갱신한다. 0보다 크다가 0이 되면 바는 그대로 두고 깨짐을 재생한다.
    // --- bAllowBreak=false(대상 교체 등)이면 깨짐 없이 즉시 반영하고 숨김도 해제한다.
    UFUNCTION(BlueprintCallable, Category = "Glitch Break")
    static void SetProgressBarPercent(UProgressBar* Bar, float Percent, bool bAllowBreak = true);

    virtual void ReleaseSlateResources(bool bReleaseChildren) override;

#if WITH_EDITOR
    virtual const FText GetPaletteCategory() override;
#endif

private:
    bool TickBreak(float DeltaTime);
    void StopTicker();
    void SetBreakTime(float Seconds) const;

    FTSTicker::FDelegateHandle TickerHandle;
    float BreakElapsed = 0.0f;
    float SavedRenderOpacity = 1.0f;
    bool bBroken = false;
    bool bHidden = false;
};
