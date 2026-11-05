#pragma once

#include "CoreMinimal.h"
#include "Extensions/UserWidgetExtension.h"
#include "UI/Foundation/TerUIEffectTypes.h"
#include "TerUITextRevealExtension.generated.h"

class UTextBlock;

// --- 공통 복호화 설정. 배치와 글꼴은 BP가 소유하며 시간은 메뉴의 위젯 시계를 따른다.
USTRUCT(BlueprintType)
struct TERGAME_API FTerUITextRevealSettings
{
    GENERATED_BODY()

    // --- 복호화 시간(초). 0이면 원문을 즉시 표시한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Text Reveal",
        meta=(ClampMin="0", Units="s"))
    float Duration = 0.4f;

    // --- 미복원 글자 교체 간격(초). 작을수록 자주 교체한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Text Reveal",
        meta=(ClampMin="0.01", Units="s"))
    float ShuffleInterval = 0.035f;

    // --- 복호화 중 원래 불투명도에 곱할 값. 완료하면 원래 불투명도로 복귀한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Text Reveal",
        meta=(ClampMin="0", ClampMax="1"))
    float UnresolvedOpacity = 0.7f;

    // --- 생성 시 공통 점멸 시간(초). 0이면 생성 점멸을 생략한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Text Reveal",
        meta=(ClampMin="0", Units="s"))
    float AppearBlinkDuration = 0.08f;

    // --- 생성 점멸 주기(초).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Text Reveal",
        meta=(ClampMin="0.01", Units="s"))
    float BlinkInterval = 0.04f;

    // --- 복호화 완료 후 두 번 점멸하는 시간(초). 0이면 생략한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Text Reveal",
        meta=(ClampMin="0", Units="s"))
    float CompleteBlinkDuration = 0.12f;

    // --- 미복원 상태에서 표시할 문자 후보. 원문은 유니코드 글자 단위를 유지한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Text Reveal")
    FString Characters = TEXT("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789%$^&");
};

// --- 위젯 계층을 변경하지 않는 복호화 재생기. 대상별 원문을 보존하고 완료 후 Tick 요구를 해제한다.
UCLASS()
class TERGAME_API UTerUITextRevealExtension : public UUserWidgetExtension
{
    GENERATED_BODY()

public:
    void Play(UTextBlock* Text, const FTerUITextRevealSettings& Settings, float Delay);
    // --- 재사용/숨김 전에 원문과 기본 불투명도를 복원하고 모든 재생을 종료한다.
    void StopAll();
    virtual bool RequiresTick() const override { return !Playbacks.IsEmpty(); }
    virtual void Tick(const FGeometry& Geometry, float DeltaTime) override;
    virtual void Destruct() override;

private:
    struct FPlayback
    {
        TWeakObjectPtr<UTextBlock> Text;
        FText FinalText;
        FText LastText;
        FTerUITextDecodeCache Cache;
        FTerUITextRevealSettings Settings;
        float Elapsed = 0.0f;
        float BaseOpacity = 1.0f;
        int32 ShuffleStep = INDEX_NONE;
    };

    void Restore(FPlayback& Playback);
    TArray<FPlayback> Playbacks;
};
