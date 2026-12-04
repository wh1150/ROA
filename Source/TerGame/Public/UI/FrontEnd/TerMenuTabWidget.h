#pragma once

#include "CommonUserWidget.h"
#include "Containers/Ticker.h"
#include "Framework/Text/TextLayout.h"
#include "TerMenuTabWidget.generated.h"

class UButton;
class UImage;
class UTextBlock;
class UWidgetAnimation;
class UTerUIButtonSkin;
class UTerMenuTabWidget;

DECLARE_MULTICAST_DELEGATE_OneParam(FTerMenuTabClicked, UTerMenuTabWidget*);

// --- 메뉴 탭의 버튼과 표시 스킨. 레이아웃은 공통 WBP에서 구성한다.
UCLASS(Abstract, Blueprintable)
class TERGAME_API UTerMenuTabWidget : public UCommonUserWidget
{
    GENERATED_BODY()

public:
    UButton* GetButton() const { return TabButton; }

    // --- 탭 버튼 클릭. 동적 행(DynamicEntryBox)처럼 탭 자신으로 구분해야 하는 곳에서 쓴다.
    FTerMenuTabClicked& OnTabClicked() { return TabClicked; }

    // --- 버튼 활성 상태를 바꾸고 호버·포커스 강조를 바로 다시 계산한다.
    void SetTabEnabled(bool bEnabled);

    UFUNCTION(BlueprintCallable, Category="Menu|Tab")
    void SetLabel(const FText& InLabel);

    UFUNCTION(BlueprintCallable, Category="Menu|Tab")
    void SetSelected(bool bSelected);

    UFUNCTION(BlueprintSetter)
    void SetHoverAlpha(float InAlpha);

    // --- 호버 시 이 탭으로 포커스를 옮길지. 포커스가 페이지 선택으로 이어지는 탭 그룹은 끈다.
    void SetFocusOnHover(bool bEnabled) { bFocusOnHover = bEnabled; }

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Menu|Tab", meta=(ToolTip="각 메뉴에서 표시할 탭 이름입니다."))
    FText Label;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Menu|Tab", meta=(ToolTip="탭 이름의 좌·중앙·우측 정렬입니다."))
    TEnumAsByte<ETextJustify::Type> LabelJustification = ETextJustify::Left;

protected:
    virtual void NativePreConstruct() override;
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;
    virtual void NativeOnAddedToFocusPath(const FFocusEvent& InFocusEvent) override;
    virtual void NativeOnRemovedFromFocusPath(const FFocusEvent& InFocusEvent) override;

    UPROPERTY(BlueprintReadOnly, Category="Menu|Tab", meta=(BindWidget))
    TObjectPtr<UButton> TabButton;

    UPROPERTY(BlueprintReadOnly, Category="Menu|Tab", meta=(BindWidgetOptional))
    TObjectPtr<UTerUIButtonSkin> TabSkin;

    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UImage> LeftBracket;

    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UImage> RightBracket;

    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UImage> Background;

    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UTextBlock> TabName;

    UPROPERTY(Transient, meta=(BindWidgetAnimOptional))
    TObjectPtr<UWidgetAnimation> Anim_Hover;

    // --- 탭 호버와 선택 색상 -----------------------------
    UPROPERTY(EditDefaultsOnly, Category="Menu|Tab|Appearance")
    FLinearColor SelectedFillColor = FLinearColor(0.07f, 0.36f, 0.92f);

    UPROPERTY(EditDefaultsOnly, Category="Menu|Tab|Appearance")
    FLinearColor SelectedInkColor = FLinearColor(0.012f, 0.045f, 0.16f);

    UPROPERTY(EditDefaultsOnly, Category="Menu|Tab|Appearance", meta=(ClampMin="0", ClampMax="1"))
    float HoverGlitterOpacity = 0.18f;

    UPROPERTY(EditDefaultsOnly, Category="Menu|Tab|Appearance", meta=(ClampMin="0", ToolTip="대괄호가 닫히기 전 한쪽 이동 거리(디자이너 단위)입니다."))
    float BracketTravel = 12.f;

    UPROPERTY(BlueprintReadWrite, BlueprintSetter=SetHoverAlpha, Interp, Category="Menu|Tab|Appearance")
    float HoverAlpha = 0.f;

    // --- 선택 연출: 배경이 중앙에서 좌우로 퍼지고 탭 이름이 점멸한다. 0초는 즉시 표시한다.
    UPROPERTY(EditDefaultsOnly, Category="Menu|Tab|Select", meta=(ClampMin="0", ToolTip="선택 배경이 중앙에서 좌우로 퍼지는 시간(초)입니다."))
    float SelectExpandDuration = 0.18f;

    UPROPERTY(EditDefaultsOnly, Category="Menu|Tab|Select", meta=(ClampMin="0", ToolTip="선택 시 탭 이름 점멸 시간(초)입니다."))
    float SelectBlinkDuration = 0.3f;

    UPROPERTY(EditDefaultsOnly, Category="Menu|Tab|Select", meta=(ClampMin="1", ToolTip="선택 시 탭 이름 점멸 횟수입니다."))
    int32 SelectBlinkCount = 3;

private:
    UFUNCTION()
    void UpdateHover();
    UFUNCTION()
    void HandleHovered();
    UFUNCTION()
    void HandleTabButtonClicked();
    void RefreshHoverTarget();
    void ApplyState();
    void ApplyMotion();
    void StartSelectEffect();
    void StopSelectEffect();
    bool TickSelectEffect(float DeltaTime);

    bool bFocusOnHover = true;
    FTerMenuTabClicked TabClicked;
    FTSTicker::FDelegateHandle SelectEffectHandle;
    float SelectEffectTime = 0.f;

    UPROPERTY(Transient, NonTransactional)
    FSlateBrush GlitterBrush;

    FVector2D BackgroundScale = FVector2D(1.f, 1.f);
    bool bBrushCached = false;
    bool bSelectedTab = false;
    bool bPreviewFocused = false;
    bool bHoverTarget = false;
};
