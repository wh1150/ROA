#include "UI/Skill/TerSkillNodeWidget.h"

#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Currency/TerCurrencyComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Skill/TerSkillDefinition.h"

namespace TerSkillNodeWidgetPrivate
{
    // --- 마스크 머티리얼의 아이콘 텍스처 파라미터 이름.
    const FName IconParameterName(TEXT("Icon"));
    // --- 후광 머티리얼의 색 파라미터 이름.
    const FName HaloColorParameterName(TEXT("Color"));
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
        FocusHalo->SetVisibility(ESlateVisibility::Hidden);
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
}

void UTerSkillNodeWidget::NativeDestruct()
{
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
}

void UTerSkillNodeWidget::UpdatePriceTag()
{
    if (!PriceTag)
    {
        return;
    }
    const bool bShow = bSelected && SkillDefinition && State != ETerSkillNodeState::Learned;
    PriceTag->SetVisibility(bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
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
    if (FocusHalo)
    {
        // --- 디자이너 미리보기에서는 에셋을 바꾸지 않도록 동적 머티리얼을 만들지 않는다.
        if (UMaterialInstanceDynamic* Material = IsDesignTime() ? nullptr : FocusHalo->GetDynamicMaterial())
        {
            Material->SetVectorParameterValue(TerSkillNodeWidgetPrivate::HaloColorParameterName, Color);
        }
    }
    if (SelectionRing)
    {
        // --- 원형 링은 브러시 외곽선으로 그리므로 외곽선 색을 바꾼다.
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
    if (FocusHalo)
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

void UTerSkillNodeWidget::ApplyState(ETerSkillNodeState InState, const FTerSkillNodeStyle& Style)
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
    ApplyColors();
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

void UTerSkillNodeWidget::ApplyColors()
{
    if (IconImage)
    {
        const FLinearColor Category = CurrentStyle.bTintIconWithCategory ? CategoryColor.Get(FLinearColor::White) : FLinearColor::White;
        IconImage->SetColorAndOpacity(Category * CurrentStyle.IconTint);
    }
    if (CoverImage)
    {
        FSlateBrush Brush = CoverImage->GetBrush();
        if (!BaseOutlineColor.IsSet())
        {
            BaseOutlineColor = Brush.OutlineSettings.Color.GetSpecifiedColor();
        }
        // --- 원형 브러시 외곽선에는 이미지 색(CoverTint)이 곱해지지 않으므로 여기서 직접 곱한다.
        FLinearColor Outline = CurrentStyle.bOutlineUsesCategoryColor
            ? CategoryColor.Get(BaseOutlineColor.GetValue()) : CurrentStyle.OutlineColor;
        Outline *= CurrentStyle.CoverTint;
        Brush.OutlineSettings.Color = Outline;
        CoverImage->SetBrush(Brush);
    }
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
