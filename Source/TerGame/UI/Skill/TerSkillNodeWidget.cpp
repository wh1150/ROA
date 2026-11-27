#include "UI/Skill/TerSkillNodeWidget.h"

#include "Animation/WidgetAnimation.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Currency/TerCurrencyComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "GameplayEffect.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Skill/TerSkillDefinition.h"

namespace TerSkillNodeWidgetPrivate
{
    // --- 마스크 머티리얼의 아이콘 텍스처 파라미터 이름.
    const FName IconParameterName(TEXT("Icon"));
    // --- 후광 머티리얼의 색 파라미터 이름.
    const FName HaloColorParameterName(TEXT("Color"));
    // --- 프레임 머티리얼의 채움·테두리 색 파라미터 이름.
    const FName FrameFillParameterName(TEXT("Fill"));
    const FName FrameOutlineParameterName(TEXT("Outline"));

    FLinearColor TintWithIcon(const FLinearColor& Base, const FLinearColor& Icon)
    {
        // --- 유색 기본값의 색조 간섭을 없애고 기존 RGB 최대 밝기와 알파를 유지한다.
        const float Brightness = FMath::Max3(Base.R, Base.G, Base.B);
        return FLinearColor(Icon.R * Brightness, Icon.G * Brightness, Icon.B * Brightness, Base.A);
    }
}

void UTerSkillNodeWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    if (NodeButton)
    {
        NodeButton->OnClicked.AddDynamic(this, &ThisClass::HandleClicked);
        NodeButton->OnHovered.AddDynamic(this, &ThisClass::HandleHovered);
        NodeButton->OnUnhovered.AddDynamic(this, &ThisClass::HandleUnhovered);
        NodeButton->OnPressed.AddDynamic(this, &ThisClass::HandlePressed);
        NodeButton->OnReleased.AddDynamic(this, &ThisClass::HandleReleased);
    }
    if (SelectionRing)
    {
        SelectionRing->SetVisibility(ESlateVisibility::Hidden);
    }
    if (FocusHalo)
    {
        // --- 선택 애니메이션이 있으면 후광 표시는 애니메이션이 맡는다.
        FocusHalo->SetVisibility(SelectAnim ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
    }
    UpdatePriceTag();
}

void UTerSkillNodeWidget::NativeConstruct()
{
    Super::NativeConstruct();
    if (SkillDefinition && !IconLoadHandle)
    {
        ApplyIcon(IconImage, SkillDefinition->Icon, IconLoadHandle);
    }
    if (UTerCurrencyComponent* Currency = UTerCurrencyComponent::GetCurrency(this))
    {
        Currency->OnNuxChanged.AddUniqueDynamic(this, &ThisClass::HandleNuxChanged);
    }
    if (bHasState)
    {
        ApplyColors();
    }
}

void UTerSkillNodeWidget::NativeDestruct()
{
    if (ColorBlendTicker.IsValid())
    {
        FTSTicker::GetCoreTicker().RemoveTicker(ColorBlendTicker);
        ColorBlendTicker.Reset();
    }
    bBlending = false;
    if (IconLoadHandle)
    {
        IconLoadHandle->CancelHandle();
        IconLoadHandle.Reset();
    }
    if (UTerCurrencyComponent* Currency = UTerCurrencyComponent::GetCurrency(this))
    {
        Currency->OnNuxChanged.RemoveDynamic(this, &ThisClass::HandleNuxChanged);
    }
    Super::NativeDestruct();
}

void UTerSkillNodeWidget::HandleNuxChanged(int32 OldNux, int32 NewNux)
{
    UpdatePriceTag();
    if (bHasState && State != ETerSkillNodeState::Learned)
    {
        ApplyColors(true);
    }
}

bool UTerSkillNodeWidget::CanPurchase() const
{
    if (!SkillDefinition || !SkillDefinition->EffectClass)
    {
        return false;
    }
    if (SkillDefinition->Price <= 0)
    {
        return true;
    }
    const UTerCurrencyComponent* Currency = UTerCurrencyComponent::GetCurrency(this);
    return Currency && Currency->CanAffordNux(SkillDefinition->Price);
}

void UTerSkillNodeWidget::UpdatePriceTag()
{
    
    if (!PriceTag)
    {
        return;
    }
    const bool bShow = (bAlwaysShowPrice || bSelected) && SkillDefinition && State != ETerSkillNodeState::Learned;

    PriceTag->SetVisibility(ESlateVisibility::Collapsed);
    
    //PriceTag->SetVisibility(bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
    if (!bShow || !PriceText)
    {
        return;
    }
    const int32 Price = SkillDefinition->Price;
    const UTerCurrencyComponent* Currency = UTerCurrencyComponent::GetCurrency(this);
    const bool bAffordable = Price <= 0 || (Currency && Currency->CanAffordNux(Price));
    PriceText->SetText(FText::Format(PriceFormat, FText::AsNumber(Price)));
    PriceText->SetColorAndOpacity(bAffordable ? PriceColor : PriceUnaffordableColor);
}

void UTerSkillNodeWidget::SetSelectionColor(const FLinearColor& Color)
{
    SelectionEffectColor = Color;
    PushSelectionColors();
}

void UTerSkillNodeWidget::PushSelectionColors()
{
    const FLinearColor Color = TerSkillNodeWidgetPrivate::TintWithIcon(SelectionEffectColor, ShownIcon);
    if (FocusHalo)
    {
        if (UMaterialInstanceDynamic* Material = IsDesignTime() ? nullptr : FocusHalo->GetDynamicMaterial())
        {
            Material->SetVectorParameterValue(TerSkillNodeWidgetPrivate::HaloColorParameterName, Color);
        }
    }
    if (SelectionRing)
    {
        FSlateBrush Brush = SelectionRing->GetBrush();
        Brush.OutlineSettings.Color = Color;
        SelectionRing->SetBrush(Brush);
    }
}

void UTerSkillNodeWidget::SetSelected(bool bInSelected)
{
    if (bSelected == bInSelected)
    {
        return;
    }
    bSelected = bInSelected;
    const ESlateVisibility SelectionVisibility = bSelected ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden;
    if (SelectionRing)
    {
        SelectionRing->SetVisibility(SelectionVisibility);
    }
    if (SelectAnim)
    {
        // --- 재생 중이면 현재 지점에서 방향만 바꿔 이어서 재생한다.
        if (bSelected)
        {
            PlayAnimationForward(SelectAnim);
        }
        else
        {
            PlayAnimationReverse(SelectAnim);
        }
    }
    else if (FocusHalo)
    {
        FocusHalo->SetVisibility(SelectionVisibility);
    }
    UpdatePriceTag();
    OnSelectedChanged(bSelected);
}

UWidget* UTerSkillNodeWidget::GetNavigationFocusTarget() const
{
    return NodeButton;
}

void UTerSkillNodeWidget::NativeOnAddedToFocusPath(const FFocusEvent& InFocusEvent)
{
    Super::NativeOnAddedToFocusPath(InFocusEvent);
    OnFocusChanged(true);
    OnNodeFocused.Broadcast(this);
}

void UTerSkillNodeWidget::NativeOnRemovedFromFocusPath(const FFocusEvent& InFocusEvent)
{
    Super::NativeOnRemovedFromFocusPath(InFocusEvent);
    OnFocusChanged(false);
}

void UTerSkillNodeWidget::SetSkillDefinition(const UTerSkillDefinition* Definition)
{
    SkillDefinition = Definition;
    ApplyIcon(IconImage, SkillDefinition ? SkillDefinition->Icon : TSoftObjectPtr<UTexture2D>(), IconLoadHandle);
    UpdatePriceTag();
}

void UTerSkillNodeWidget::ApplyIcon(UImage* Image, const TSoftObjectPtr<UTexture2D>& Icon, TSharedPtr<FStreamableHandle>& LoadHandle)
{
    // 선택이 바뀌면 이전 요청을 취소하여 늦게 도착한 아이콘이 새 선택을 덮어쓰지 않게 한다.
    if (LoadHandle)
    {
        LoadHandle->CancelHandle();
        LoadHandle.Reset();
    }
    ApplyIcon(Image, Icon.Get());
    if (Image && Icon.IsPending())
    {
        LoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Icon.ToSoftObjectPath(),
            FStreamableDelegate::CreateWeakLambda(Image, [Image, Icon]()
            {
                ApplyIcon(Image, Icon.Get());
            }));
    }
}

void UTerSkillNodeWidget::ApplyIcon(UImage* Image, UTexture2D* Icon)
{
    if (!Image)
    {
        return;
    }
    if (Icon)
    {
        if (Cast<UMaterialInterface>(Image->GetBrush().GetResourceObject()))
        {
            // --- 마스크 머티리얼은 유지하고 아이콘 텍스처만 바꾼다.
            if (UMaterialInstanceDynamic* Material = Image->GetDynamicMaterial())
            {
                Material->SetTextureParameterValue(TerSkillNodeWidgetPrivate::IconParameterName, Icon);
            }
        }
        else
        {
            // --- 아이콘 크기는 BP 배치를 유지한다.
            Image->SetBrushFromTexture(Icon, false);
        }
    }
    Image->SetVisibility(Icon ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
}

void UTerSkillNodeWidget::SetGuideHighlighted(bool bHighlighted)
{
    if (bGuideHighlighted == bHighlighted)
    {
        return;
    }

    bGuideHighlighted = bHighlighted;
    OnGuideHighlightChanged(bHighlighted);
}

void UTerSkillNodeWidget::ApplyState(ETerSkillNodeState InState, const FTerSkillNodeStyle& Style, const bool bBlend)
{
    if (CoverImage)
    {
        if (Style.CoverBrush.GetResourceObject())
        {
            CoverImage->SetBrush(Style.CoverBrush);
            BaseOutlineColor.Reset();
        }
        CoverImage->SetColorAndOpacity(Style.CoverTint);
    }
    const bool bChanged = !bHasState || State != InState;
    State = InState;
    bHasState = true;
    CurrentStyle = Style;
    ApplyColors(bBlend);
    UpdatePriceTag();
    if (bChanged)
    {
        OnStateChanged(State);
    }
}

void UTerSkillNodeWidget::SetCategoryColor(const FLinearColor& Color)
{
    CategoryColor = Color;
    if (bHasState)
    {
        ApplyColors();
    }
}

void UTerSkillNodeWidget::ApplyColors(const bool bBlend)
{
    const FLinearColor Category = CurrentStyle.bTintIconWithCategory ? CategoryColor.Get(FLinearColor::White) : FLinearColor::White;
    TargetIcon = Category * CurrentStyle.IconTint;
    TargetFill = CurrentStyle.FillColor;
    const bool bMaterialFrame = CoverImage && Cast<UMaterialInterface>(CoverImage->GetBrush().GetResourceObject());
    if (CoverImage && !bMaterialFrame && !BaseOutlineColor.IsSet())
    {
        BaseOutlineColor = CoverImage->GetBrush().OutlineSettings.Color.GetSpecifiedColor();
    }
    // --- 테두리에는 이미지 색(CoverTint)이 곱해지지 않으므로 여기서 직접 곱한다.
    const FLinearColor OutlineBase = bMaterialFrame ? CurrentStyle.OutlineColor : BaseOutlineColor.Get(CurrentStyle.OutlineColor);
    TargetOutline = (CurrentStyle.bOutlineUsesCategoryColor ? CategoryColor.Get(OutlineBase) : CurrentStyle.OutlineColor)
        * CurrentStyle.CoverTint;

    if (State != ETerSkillNodeState::Learned)
    {
        const bool bUnlocked = State == ETerSkillNodeState::Available;
        TargetOutline = bUnlocked ? UnlockedOutlineColor : UnavailableColor;
        TargetIcon = bUnlocked && CanPurchase() ? PurchasableIconColor : UnavailableColor;
    }

    if (bBlend && bHasShownColors && StateBlendDuration > 0.0f && !IsDesignTime())
    {
        FromIcon = ShownIcon;
        FromFill = ShownFill;
        FromOutline = ShownOutline;
        BlendElapsed = 0.0f;
        bBlending = true;
        if (!ColorBlendTicker.IsValid())
        {
            ColorBlendTicker = FTSTicker::GetCoreTicker().AddTicker(
                FTickerDelegate::CreateUObject(this, &ThisClass::TickColorBlend));
        }
        return;
    }
    bBlending = false;
    bHasShownColors = true;
    ShownIcon = TargetIcon;
    ShownFill = TargetFill;
    ShownOutline = TargetOutline;
    PushColors();
}

void UTerSkillNodeWidget::PlayStateArrivalAnimation(const ETerSkillNodeState NewState)
{
    UWidgetAnimation* ArrivalAnim = NewState == ETerSkillNodeState::Learned ? LearnAnim.Get()
        : NewState == ETerSkillNodeState::Available ? UnlockAnim.Get() : nullptr;
    if (ArrivalAnim)
    {
        PlayAnimation(ArrivalAnim);
    }
}

void UTerSkillNodeWidget::PushColors()
{
    if (IconImage)
    {
        IconImage->SetColorAndOpacity(ShownIcon);
    }
    if (CoverImage && Cast<UMaterialInterface>(CoverImage->GetBrush().GetResourceObject()))
    {
        // --- 이 UI 머티리얼은 이미지 Tint를 읽지 않으므로 실제 출력 파라미터에 색을 반영한다.
        CoverImage->SetColorAndOpacity(CurrentStyle.CoverTint);
        // --- 프레임 머티리얼: 채움·테두리 색을 파라미터로 넣는다. 디자이너에서는 에셋 기본색으로 보인다.
        if (UMaterialInstanceDynamic* Material = IsDesignTime() ? nullptr : CoverImage->GetDynamicMaterial())
        {
            Material->SetVectorParameterValue(TerSkillNodeWidgetPrivate::FrameFillParameterName,
                TerSkillNodeWidgetPrivate::TintWithIcon(ShownFill, ShownIcon));
            Material->SetVectorParameterValue(TerSkillNodeWidgetPrivate::FrameOutlineParameterName,
                State == ETerSkillNodeState::Learned
                    ? TerSkillNodeWidgetPrivate::TintWithIcon(ShownOutline, ShownIcon) : ShownOutline);
        }
    }
    else if (CoverImage)
    {
        FSlateBrush Brush = CoverImage->GetBrush();
        Brush.OutlineSettings.Color = ShownOutline;
        CoverImage->SetBrush(Brush);
    }
    PushSelectionColors();
}

bool UTerSkillNodeWidget::TickColorBlend(float InDeltaTime)
{
    if (!bBlending)
    {
        ColorBlendTicker.Reset();
        return false;
    }
    BlendElapsed += InDeltaTime;
    const float Alpha = FMath::Clamp(BlendElapsed / FMath::Max(StateBlendDuration, 0.001f), 0.0f, 1.0f);
    const float Eased = FMath::InterpEaseInOut(0.0f, 1.0f, Alpha, 2.0f);
    ShownIcon = FMath::Lerp(FromIcon, TargetIcon, Eased);
    ShownFill = FMath::Lerp(FromFill, TargetFill, Eased);
    ShownOutline = FMath::Lerp(FromOutline, TargetOutline, Eased);
    PushColors();
    bBlending = Alpha < 1.0f;
    if (!bBlending) { ColorBlendTicker.Reset(); }
    return bBlending;
}

void UTerSkillNodeWidget::HandleClicked()
{
    OnNodeClicked.Broadcast(this);
}

void UTerSkillNodeWidget::HandleHovered()
{
    OnNodeHovered.Broadcast(this, true);
}

void UTerSkillNodeWidget::HandleUnhovered()
{
    OnNodeHovered.Broadcast(this, false);
}

void UTerSkillNodeWidget::HandlePressed()
{
    OnNodePressed.Broadcast(this);
}

void UTerSkillNodeWidget::HandleReleased()
{
    OnNodeReleased.Broadcast(this);
}
