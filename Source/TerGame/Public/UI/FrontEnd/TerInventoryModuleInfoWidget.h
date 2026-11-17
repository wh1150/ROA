#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Misc/Optional.h"
#include "Styling/SlateColor.h"
#include "UI/Foundation/TerUIEffectTypes.h"
#include "UI/Viewmodel/TerItemEntryViewModel.h"
#include "TerInventoryModuleInfoWidget.generated.h"

class UDynamicEntryBox;
class UTerModuleInfoViewModel;
class UTerModuleEffectLineViewModel;

// --- 효과 행의 텍스트와 아이콘 색은 각각 조정한다. -----------------------------
USTRUCT(BlueprintType)
struct FTerModuleInfoLineStyle
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Style",
        meta=(ToolTip="효과 설명의 텍스트 색상입니다."))
    FLinearColor TextColor = FLinearColor::White;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Style",
        meta=(ToolTip="효과 행 앞에 표시되는 아이콘 색상입니다."))
    FLinearColor IconColor = FLinearColor::White;
};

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
    bool SetModuleStatus(const FText& EquipmentStatus, const FText& SetBonusStatus,
        const FText& SetEffectHeading, const FText& SetEffects,
        const TArray<FTerInventorySetEffectLine>& SetEffectLines, bool bEquipped);

    // --- 현재 정보로 생성·복호화·완료 점멸을 다시 실행한다.
    UFUNCTION(BlueprintCallable, Category="Inventory|Module Info")
    void ReplayReveal();

    void SetPowerInfo(const FText& PowerText);
    bool SetSpecialEffectInfo(const FText& Heading, const TArray<FText>& Effects);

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

    // --- 세트 제목의 색상이다. 기존 WBP에서 저장한 프로퍼티 이름을 유지한다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Module Info|Colors",
        meta=(DisplayName="Set Heading Color"))
    FLinearColor ActiveSetEffectColor = FLinearColor(0.18f, 0.55f, 1.0f);

    // --- 활성화되지 않은 세트 효과 설명의 색상이다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Module Info|Colors")
    FLinearColor InactiveSetEffectColor = FLinearColor(0.55f, 0.55f, 0.55f);

    // --- 미충족 세트 단계와 미장착 상태 문구의 색상이다.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Module Info|Colors")
    FLinearColor UnmetStatusColor = FLinearColor(0.18f, 0.78f, 0.34f);

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Module Info|Headers",
        meta=(ToolTip="일반효과 제목의 텍스트 색상입니다."))
    FLinearColor NormalHeaderColor = FLinearColor(0.18f, 0.55f, 1.0f);

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Module Info|Headers",
        meta=(ToolTip="세트효과 제목의 텍스트 색상입니다."))
    FLinearColor SetHeaderColor = FLinearColor(0.18f, 0.78f, 0.34f);

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Module Info|Headers",
        meta=(ToolTip="특수효과 제목의 텍스트 색상입니다."))
    FLinearColor SpecialHeaderColor = FLinearColor(1.0f, 0.42f, 0.05f);

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Module Info|Headers",
        meta=(ToolTip="WattInfo의 전력 텍스트 색상입니다."))
    FLinearColor WattTextColor = FLinearColor(1.0f, 0.85f, 0.05f);

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Module Info|Rows",
        meta=(ToolTip="일반효과 행의 텍스트와 아이콘 색상을 각각 지정합니다."))
    FTerModuleInfoLineStyle NormalEffectStyle;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Module Info|Rows",
        meta=(ToolTip="활성화된 세트 단계와 효과의 텍스트/아이콘 색상입니다. 단계 행은 아이콘을 숨깁니다."))
    FTerModuleInfoLineStyle ActiveSetEffectStyle {FLinearColor(0.18f, 0.55f, 1.0f), FLinearColor(0.18f, 0.55f, 1.0f)};

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Module Info|Rows",
        meta=(ToolTip="비활성 세트 효과의 텍스트/아이콘 색상입니다. 기본은 회색 텍스트와 초록 아이콘입니다."))
    FTerModuleInfoLineStyle ProgressSetEffectStyle {FLinearColor(0.55f, 0.55f, 0.55f), FLinearColor(0.18f, 0.78f, 0.34f)};

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Module Info|Rows",
        meta=(ToolTip="진행 중인 세트 단계 제목의 텍스트 색상입니다. 단계 행에는 아이콘이 없습니다."))
    FLinearColor ProgressSetStageTextColor = FLinearColor(0.18f, 0.78f, 0.34f);

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Module Info|Rows",
        meta=(ToolTip="특수효과 설명의 텍스트와 아이콘 색상을 각각 지정합니다."))
    FTerModuleInfoLineStyle SpecialEffectStyle {FLinearColor(1.0f, 0.42f, 0.05f), FLinearColor(1.0f, 0.42f, 0.05f)};

protected:
    // --- 필요한 효과 행 생성은 WBP의 Dynamic Entry Box 그래프가 담당한다.
    UFUNCTION(BlueprintImplementableEvent, Category="Inventory|Module Info")
    void EnsureSetEffectRows(int32 RequiredCount);

    UPROPERTY(BlueprintReadOnly, Category="Inventory|Module Info", meta=(BindWidgetOptional))
    TObjectPtr<UDynamicEntryBox> SetEffectEntries;

    // --- 설명 유무가 바뀔 때 BP가 빈 설명 행의 Visibility를 결정한다.
    UFUNCTION(BlueprintImplementableEvent, Category="Inventory|Module Info")
    void OnDescriptionPresenceChanged(bool bHasDescription);

    virtual void NativeOnInitialized() override;
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;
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
    // --- 개편된 일반·세트 효과 열의 디자이너 위젯을 캐시한다.
    void InitializeEffectColumns();
    void UpdateSetEffectRows(const FText& Fallback, const TArray<FTerInventorySetEffectLine>& EffectLines);
    void ApplyEffectTextColors();

    // --- 디자이너의 공통 행 위젯을 재사용해 효과를 한 줄씩 표시한다.
    void UpdateEffectEntries(UDynamicEntryBox& Box, const TArray<FText>& Texts,
        TArray<TObjectPtr<UTextBlock>>& Rows,
        TArray<TObjectPtr<UTerModuleEffectLineViewModel>>& ViewModels, int32 RevealRow);

    // --- WBP의 Manual ViewModel 소스 이름이다. -----------------------------
    UPROPERTY(EditDefaultsOnly, Category="Inventory|Module Info|Binding",
        meta=(ToolTip="본문 WBP에 배치한 Manual ViewModel 소스 이름입니다."))
    FName InfoViewModelName = TEXT("ModuleInfoData");

    UPROPERTY(EditDefaultsOnly, Category="Inventory|Module Info|Binding",
        meta=(ToolTip="공통 효과 행 WBP의 Manual ViewModel 소스 이름입니다."))
    FName EffectLineViewModelName = TEXT("EffectLine");

    UPROPERTY(Transient, NonTransactional)
    TObjectPtr<UTerModuleInfoViewModel> InfoViewModel;

    UPROPERTY(Transient, NonTransactional)
    TArray<TObjectPtr<UTerModuleEffectLineViewModel>> NormalEffectViewModels;

    UPROPERTY(Transient, NonTransactional)
    TArray<TObjectPtr<UTerModuleEffectLineViewModel>> SetEffectViewModels;

    UPROPERTY(Transient, NonTransactional)
    TArray<TObjectPtr<UTerModuleEffectLineViewModel>> UniqueEffectViewModels;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UTextBlock>> UniqueEffectRows;

    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UDynamicEntryBox> UniqueEffectEntries;

    UPROPERTY(Transient)
    TObjectPtr<UWidget> UniqueEffectLayoutWidget;

    FText SpecialEffectHeadingText;
    TArray<FText> SpecialEffectTexts;
    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UDynamicEntryBox> NormalEffectEntries;

    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UDynamicEntryBox> SpecialEffectEntries;

    UPROPERTY(Transient)
    TObjectPtr<UWidget> NormalEffectLayoutWidget;

    UPROPERTY(Transient)
    TObjectPtr<UWidget> SpecialEffectLayoutWidget;

    UPROPERTY(Transient)
    TObjectPtr<UWidget> DescriptionLayoutWidget;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UTextBlock>> NormalEffectRows;

    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> SetEffectHeadingWidget;

    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> SetEffectsWidget;

    UPROPERTY(Transient)
    TObjectPtr<UTextBlock> EquipmentStatusWidget;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UTextBlock>> SetEffectRows;

    FText EquipmentStatusText;
    FText SetBonusStatusText;
    FText SetEffectHeadingText;
    FText SetEffectsText;
    TArray<FTerInventorySetEffectLine> CachedSetEffectLines;
    bool bModuleStatusInitialized = false;
    bool bEquipmentStatusEquipped = false;
    TOptional<FSlateColor> DefaultEquipmentStatusColor;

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
