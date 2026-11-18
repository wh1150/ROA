#include "UI/FrontEnd/TerMenuTabWidget.h"

#include "Blueprint/WidgetTree.h"
#include "GameFramework/PlayerController.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Brushes/SlateColorBrush.h"
#include "UI/Style/TerUIPalette.h"
#include "UI/Style/TerUISkinWidget.h"
#include "UI/Foundation/TerUIEffectLibrary.h"

void UTerMenuTabWidget::SetLabel(const FText& InLabel)
{
    Label = InLabel;
    if (TabName)
    {
        TabName->SetText(Label);
    }
    else if (TabSkin)
    {
        TabSkin->SetLabelText(Label);
    }
}

void UTerMenuTabWidget::SetSelected(bool bSelected)
{
    if (bSelectedTab == bSelected)
    {
        return;
    }
    bSelectedTab = bSelected;
    ApplyState();
    UpdateHover();
    if (bSelectedTab && !IsDesignTime())
    {
        StartSelectEffect();
    }
    else
    {
        StopSelectEffect();
    }
}

void UTerMenuTabWidget::StartSelectEffect()
{
    SelectEffectTime = 0.f;
    if (!SelectEffectHandle.IsValid())
    {
        // --- 일시정지 중인 메뉴에서도 재생되도록 코어 티커를 쓰고, 연출 중에만 등록한다.
        SelectEffectHandle = FTSTicker::GetCoreTicker().AddTicker(
            FTickerDelegate::CreateUObject(this, &ThisClass::TickSelectEffect));
    }
    TickSelectEffect(0.f);
}

void UTerMenuTabWidget::StopSelectEffect()
{
    if (SelectEffectHandle.IsValid())
    {
        FTSTicker::GetCoreTicker().RemoveTicker(SelectEffectHandle);
        SelectEffectHandle.Reset();
    }
    UTerUIEffectLibrary::ApplyOpacity(TabName, 1.f);
    if (Background && bSelectedTab)
    {
        Background->SetRenderScale(FVector2D(1.f, 1.f));
    }
}

bool UTerMenuTabWidget::TickSelectEffect(const float DeltaTime)
{
    SelectEffectTime += DeltaTime;
    const float ExpandAlpha = SelectExpandDuration > 0.f
        ? UTerUIEffectLibrary::EvaluateProgress(nullptr, SelectEffectTime / SelectExpandDuration, true) : 1.f;
    if (Background)
    {
        Background->SetRenderScale(FVector2D(ExpandAlpha, 1.f));
    }
    const float BlinkProgress = SelectBlinkDuration > 0.f ? SelectEffectTime / SelectBlinkDuration : 1.f;
    UTerUIEffectLibrary::ApplyOpacity(TabName,
        BlinkProgress >= 1.f ? 1.f : UTerUIEffectLibrary::GetToggleBlink(BlinkProgress, SelectBlinkCount));
    if (ExpandAlpha >= 1.f && BlinkProgress >= 1.f)
    {
        SelectEffectHandle.Reset();
        return false;
    }
    return true;
}

void UTerMenuTabWidget::NativePreConstruct()
{
    Super::NativePreConstruct();
    SetLabel(Label);
    if (TabName)
    {
        TabName->SetJustification(LabelJustification);
        // --- 버튼 폭 전체를 텍스트 영역으로 써야 좌·우측 정렬이 버튼 가장자리에 맞는다.
        if (UButtonSlot* NameSlot = Cast<UButtonSlot>(TabName->Slot))
        {
            NameSlot->SetHorizontalAlignment(HAlign_Fill);
        }
    }
    if (Background && !bBrushCached)
    {
        GlitterBrush = Background->GetBrush();
        BackgroundScale = Background->GetRenderTransform().Scale;
        bBrushCached = true;
    }
    ApplyState();
}

void UTerMenuTabWidget::NativeConstruct()
{
    Super::NativeConstruct();
    if (TabName)
    {
        TerUIPalette::ClearButtonStyle(TabButton);
    }
    TabButton->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleHovered);
    TabButton->OnUnhovered.AddUniqueDynamic(this, &ThisClass::UpdateHover);
    UpdateHover();
}

void UTerMenuTabWidget::HandleHovered()
{
    // --- 호버한 탭이 포커스를 가져가 호버가 끝나도 마지막으로 가리킨 탭이 강조·확인 대상으로 남는다.
    if (bFocusOnHover && TabButton->GetIsEnabled())
    {
        if (APlayerController* PlayerController = GetOwningPlayer())
        {
            TabButton->SetUserFocus(PlayerController);
        }
    }
    UpdateHover();
}

void UTerMenuTabWidget::NativeDestruct()
{
    TabButton->OnHovered.RemoveDynamic(this, &ThisClass::HandleHovered);
    TabButton->OnUnhovered.RemoveDynamic(this, &ThisClass::UpdateHover);
    StopSelectEffect();
    if (Anim_Hover)
    {
        StopAnimation(Anim_Hover);
    }
    bPreviewFocused = false;
    bHoverTarget = false;
    SetHoverAlpha(0.f);
    Super::NativeDestruct();
}

void UTerMenuTabWidget::NativeOnAddedToFocusPath(const FFocusEvent& InFocusEvent)
{
    Super::NativeOnAddedToFocusPath(InFocusEvent);
    // --- 클릭으로 받은 포커스도 마지막 선택으로 보고 강조를 유지한다.
    bPreviewFocused = true;
    UpdateHover();
}

void UTerMenuTabWidget::NativeOnRemovedFromFocusPath(const FFocusEvent& InFocusEvent)
{
    Super::NativeOnRemovedFromFocusPath(InFocusEvent);
    bPreviewFocused = false;
    UpdateHover();
}

void UTerMenuTabWidget::UpdateHover()
{
    // --- 같은 위젯 트리의 탭은 한 곳만 강조한다. 호버 변화가 형제 탭의 포커스 표시도 바꾸므로 함께 갱신한다.
    if (UWidgetTree* Tree = Cast<UWidgetTree>(GetOuter()))
    {
        Tree->ForEachWidget([](UWidget* Widget)
        {
            if (UTerMenuTabWidget* Tab = Cast<UTerMenuTabWidget>(Widget))
            {
                Tab->RefreshHoverTarget();
            }
        });
        return;
    }
    RefreshHoverTarget();
}

bool UTerMenuTabWidget::IsSiblingTabHovered() const
{
    const UWidgetTree* Tree = Cast<UWidgetTree>(GetOuter());
    if (!Tree)
    {
        return false;
    }
    bool bHovered = false;
    Tree->ForEachWidget([this, &bHovered](UWidget* Widget)
    {
        const UTerMenuTabWidget* Tab = Cast<UTerMenuTabWidget>(Widget);
        bHovered |= Tab && Tab != this && Tab->TabButton && Tab->TabButton->IsHovered();
    });
    return bHovered;
}

void UTerMenuTabWidget::RefreshHoverTarget()
{
    // --- 마우스가 올라간 탭이 우선이고, 다른 탭이 호버되지 않았을 때만 키보드·패드 포커스 탭을 강조한다.
    const bool bShouldHover = TabButton && TabButton->GetIsEnabled() &&
        (TabButton->IsHovered()); // || (bPreviewFocused && !IsSiblingTabHovered()));
    if (bHoverTarget == bShouldHover)
    {
        return;
    }
    bHoverTarget = bShouldHover;
    if (Anim_Hover)
    {
        if (bHoverTarget)
        {
            PlayAnimationForward(Anim_Hover);
        }
        else
        {
            PlayAnimationReverse(Anim_Hover);
        }
        return;
    }
    SetHoverAlpha(bHoverTarget ? 1.f : 0.f);
}

void UTerMenuTabWidget::SetHoverAlpha(const float InAlpha)
{
    HoverAlpha = FMath::Clamp(InAlpha, 0.f, 1.f);
    ApplyMotion();
}

void UTerMenuTabWidget::ApplyState()
{
    if (TabSkin)
    {
        TabSkin->SetSelected(bSelectedTab);
    }
    const FLinearColor Ink = bSelectedTab ? SelectedInkColor : FLinearColor::White;
    if (TabName)
    {
        TabName->SetColorAndOpacity(FSlateColor(Ink));
    }
    if (LeftBracket)
    {
        LeftBracket->SetColorAndOpacity(FLinearColor::White);
        LeftBracket->SetVisibility(ESlateVisibility::HitTestInvisible);
    }
    if (RightBracket)
    {
        RightBracket->SetColorAndOpacity(FLinearColor::White);
        RightBracket->SetVisibility(ESlateVisibility::HitTestInvisible);
    }
    if (Background && bBrushCached)
    {
        Background->SetVisibility(ESlateVisibility::HitTestInvisible);
        if (bSelectedTab)
        {
            Background->SetBrush(FSlateColorBrush(SelectedFillColor));
            Background->SetRenderScale(FVector2D(1.f, 1.f));
        }
        else
        {
            Background->SetBrush(GlitterBrush);
            Background->SetRenderScale(BackgroundScale);
        }
    }
    ApplyMotion();
}

void UTerMenuTabWidget::ApplyMotion()
{
    // --- 대괄호는 호버 표시 전용이다. 선택만 된 탭에서는 숨기고 호버 중이면 선택 탭에도 표시한다.
    const float BracketAmount = HoverAlpha;
    const float Offset = (1.f - BracketAmount) * BracketTravel;
    if (LeftBracket)
    {
        LeftBracket->SetRenderOpacity(BracketAmount);
        LeftBracket->SetRenderTranslation(FVector2D(-Offset, 0.f));
    }
    if (RightBracket)
    {
        RightBracket->SetRenderOpacity(BracketAmount);
        RightBracket->SetRenderTranslation(FVector2D(Offset, 0.f));
    }
    if (Background)
    {
        Background->SetRenderOpacity(bSelectedTab ? 1.f : HoverGlitterOpacity * HoverAlpha);
    }
}
