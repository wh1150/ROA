#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/Foundation/TerUIEffectTypes.h"
#include "TerInventoryModuleInfoWidget.generated.h"

// --- 모듈 정보에 타겟 Scan Info의 문자 복원·시차 점멸을 적용한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerInventoryModuleInfoWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    // --- 모듈 정보를 갱신하고 복호화 연출을 다시 시작한다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Module Info")
    void SetModuleInfo(const FText& Name, const FText& Description, const FText& Stats);

    // --- 장착/세트 상태 원문을 준비한다. 본문과 함께 갱신한 뒤 호출자가 복호화를 재생한다.
    bool SetModuleStatus(const FText& EquipmentStatus, const FText& SetBonusStatus);

    // --- 현재 정보로 생성·복호화·완료 점멸을 다시 실행한다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Module Info")
    void ReplayReveal();

    // --- 각 행이 완성되기까지 걸리는 시간(초).
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Module Info|Text",
        meta=(ClampMin="0.0"))
    float RevealDuration = 0.6f;

    // --- 윗줄 완료를 기다리지 않는 행별 시작 간격(초). 고정 시드의 랜덤 편차를 적용한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Module Info|Text",
        meta=(ClampMin="0.0"))
    float RowStartInterval = 0.06f;

    // --- 복호화 중 임의 문자를 교체하는 간격(초).
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Module Info|Text",
        meta=(ClampMin="0.01"))
    float ShuffleInterval = 0.035f;

    // --- 복호화 중의 불투명도. 완료 후에는 1로 돌아간다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Module Info|Text",
        meta=(ClampMin="0.0", ClampMax="1.0"))
    float UnresolvedOpacity = 0.7f;

    // --- 원문 복원 전 임시로 표시할 문자 목록.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Module Info|Text")
    FString ScrambleCharacters = TEXT("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789%$^&");

    // --- 행·이미지·보더의 생성 점멸 길이(초).
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Module Info|Blink",
        meta=(ClampMin="0.0"))
    float AppearBlinkDuration = 0.12f;

    // --- 생성 점멸의 주기(초).
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Module Info|Blink",
        meta=(ClampMin="0.01"))
    float BlinkInterval = 0.04f;

    // --- 복호화 완료 후 두 번 점멸하는 시간(초).
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Module Info|Blink",
        meta=(ClampMin="0.0"))
    float CompleteBlinkDuration = 0.2f;

protected:
    // --- 설명 유무가 바뀔 때 BP가 빈 설명 행의 Visibility를 결정한다.
    UFUNCTION(BlueprintImplementableEvent, Category="Inventory|Module Info")
    void OnDescriptionPresenceChanged(bool bHasDescription);

    virtual void NativeOnInitialized() override;
    virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;

    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UTextBlock> ModuleNameText;

    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UTextBlock> ModuleDescriptionText;

    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UTextBlock> ModuleStatsText;

    UPROPERTY(BlueprintReadOnly, Category="Inventory|Module Info", meta=(BindWidgetOptional))
    TObjectPtr<UTextBlock> MarkerNameText_3;

    UPROPERTY(BlueprintReadOnly, Category="Inventory|Module Info", meta=(BindWidgetOptional))
    TObjectPtr<UTextBlock> MarkerNameText_4;

private:
    FText EquipmentStatusText;
    FText SetBonusStatusText;

    // --- 고정된 Designer 계층은 한 번만 읽고, 재생 중인 원문·색상은 시작 전에 복원한다.
    void CacheRevealWidgets();
    void RestoreRevealContent();
    void StartReveal();

    UPROPERTY(Transient)
    TArray<FTerTargetTextLine> Lines;

    UPROPERTY(Transient)
    TArray<FTerTargetScanVisual> Visuals;

    TArray<int32> ActiveLines;
    TArray<int32> ActiveVisuals;
    TArray<float> LineStartTimes;
    TArray<FString> RandomGlyphs;
    FString CachedScrambleCharacters;
    float Elapsed = 0.0f;
    int32 LastShuffleStep = INDEX_NONE;
    bool bRevealing = false;
};
