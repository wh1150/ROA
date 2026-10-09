#include "UI/TargetInfo/TerArmorInfoWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UI/TargetInfo/TerArmorInfoViewModel.h"
#include "UI/TargetInfo/TerTargetInfoComponent.h"

// --- Widget 생명주기 ---------------------------------------------------------------------------------

UTerArmorInfoWidget::UTerArmorInfoWidget(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    InfoKind = ETerTargetInfoKind::Armor;
}

TSharedRef<SWidget> UTerArmorInfoWidget::RebuildWidget()
{
    if (WidgetTree && !WidgetTree->RootWidget)
    {
        // 빈 WBP도 바로 사용할 수 있는 기본 레이아웃. 직접 작성한 WBP 트리는 유지한다.
        UOverlay* Root = WidgetTree->ConstructWidget<UOverlay>(
            UOverlay::StaticClass(), TEXT("Root"));
        WidgetTree->RootWidget = Root;
        UVerticalBox* Content = WidgetTree->ConstructWidget<UVerticalBox>(
            UVerticalBox::StaticClass(), TEXT("InfoContent"));
        UOverlaySlot* ContentSlot = Root->AddChildToOverlay(Content);
        ContentSlot->SetHorizontalAlignment(HAlign_Left);
        ContentSlot->SetVerticalAlignment(VAlign_Top);
        InfoPanel = Content;
        ArmorName = WidgetTree->ConstructWidget<UTextBlock>(
            UTextBlock::StaticClass(), TEXT("ArmorName"));
        ShieldRow = WidgetTree->ConstructWidget<UHorizontalBox>(
            UHorizontalBox::StaticClass(), TEXT("ShieldRow"));
        Content->AddChildToVerticalBox(ArmorName);
        Content->AddChildToVerticalBox(ShieldRow);
    }
    return Super::RebuildWidget();
}

void UTerArmorInfoWidget::NativeConstruct()
{
    if (!ViewModel)
    {
        ViewModel = NewObject<UTerArmorInfoViewModel>(this);
    }
    ViewModel->RemoveAllFieldValueChangedDelegates(this);
    const auto Changed = INotifyFieldValueChanged::FFieldValueChangedDelegate::CreateUObject(
        this, &ThisClass::HandleModelChanged);
    ViewModel->AddFieldValueChangedDelegate(
        UTerArmorInfoViewModel::FFieldNotificationClassDescriptor::DisplayName, Changed);
    ViewModel->AddFieldValueChangedDelegate(
        UTerArmorInfoViewModel::FFieldNotificationClassDescriptor::Shields, Changed);
    Super::NativeConstruct();
    HandleModelChanged(ViewModel, {});
}

void UTerArmorInfoWidget::NativeDestruct()
{
    ClearShieldBindings();
    if (ViewModel)
    {
        ViewModel->RemoveAllFieldValueChangedDelegates(this);
    }
    Super::NativeDestruct();
}

void UTerArmorInfoWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
    Super::NativeTick(Geometry, DeltaTime);
    if (ViewModel)
    {
        ViewModel->AdvanceDissolve(DeltaTime, ShieldDissolveDuration);
    }
}

// --- Component → ViewModel -----------------------------------------------------------------------

bool UTerArmorInfoWidget::SetCompactLayout(bool bCompact)
{
    UVerticalBox* Content = Cast<UVerticalBox>(InfoPanel);
    if (!Content || !ArmorName || !ShieldRow || !WidgetTree) return false;
    if (bCompact)
    {
        if (!OriginalArmorChildren.IsEmpty()) return true;
        if (ArmorName->GetParent() != Content || ShieldRow->GetParent() != Content) return false;
        // 스페이서와 슬롯 설정도 보관하여 락온 재표시 때 원래 Designer 배치를 복원한다.
        for (UWidget* Child : Content->GetAllChildren())
        {
            OriginalArmorChildren.Add(Child);
            OriginalArmorSlots.Add(CastChecked<UVerticalBoxSlot>(Child->Slot));
        }
        if (!CompactRow)
        {
            CompactRow = WidgetTree->ConstructWidget<UHorizontalBox>(
                UHorizontalBox::StaticClass(), TEXT("ArmorCompactRow"));
        }
        Content->ClearChildren();
        UHorizontalBoxSlot* NameSlot = CompactRow->AddChildToHorizontalBox(ArmorName);
        NameSlot->SetVerticalAlignment(VAlign_Center);
        NameSlot->SetPadding(FMargin(0.0f, 0.0f, FMath::Max(0.0f, CompactNameGap), 0.0f));
        CompactRow->AddChildToHorizontalBox(ShieldRow)->SetVerticalAlignment(VAlign_Center);
        Content->AddChildToVerticalBox(CompactRow);
    }
    else
    {
        if (OriginalArmorChildren.IsEmpty()) return true;
        CompactRow->ClearChildren();
        Content->ClearChildren();
        for (int32 Index = 0; Index < OriginalArmorChildren.Num(); ++Index)
        {
            UVerticalBoxSlot* RestoredSlot = Content->AddChildToVerticalBox(
                OriginalArmorChildren[Index]);
            const UVerticalBoxSlot* Original = OriginalArmorSlots[Index];
            RestoredSlot->SetPadding(Original->GetPadding());
            RestoredSlot->SetSize(Original->GetSize());
            RestoredSlot->SetHorizontalAlignment(Original->GetHorizontalAlignment());
            RestoredSlot->SetVerticalAlignment(Original->GetVerticalAlignment());
        }
        OriginalArmorChildren.Reset();
        OriginalArmorSlots.Reset();
    }
    InfoPanel->ForceLayoutPrepass();
    return true;
}

void UTerArmorInfoWidget::HandleInfoChanged()
{
    if (ViewModel)
    {
        const UTerTargetInfoComponent* Target = GetLockOnTarget();
        const FTerTargetArmorBinding* Armor = Target
            && Target->ArmorBindings.IsValidIndex(ArmorIndex)
            ? &Target->ArmorBindings[ArmorIndex] : nullptr;
        ViewModel->SetArmorData(Armor);
    }
    Super::HandleInfoChanged();
}

// --- ViewModel → View 네이티브 FieldNotify 바인딩 -------------------------------------------------------

void UTerArmorInfoWidget::HandleModelChanged(UObject* Object, UE::FieldNotification::FFieldId Field)
{
    if (Object == ViewModel)
    {
        if (ArmorName)
        {
            SetInfoText(ArmorName, ViewModel->DisplayName, 0);
        }
        if (!Field.IsValid()
            || Field == UTerArmorInfoViewModel::FFieldNotificationClassDescriptor::Shields)
        {
            RebuildShieldImages();
        }
        return;
    }
    for (FTerArmorShieldVisual& Visual : ShieldVisuals)
    {
        if (Visual.Model == Object)
        {
            RefreshShieldImage(Visual);
            return;
        }
    }
}

void UTerArmorInfoWidget::ClearShieldBindings()
{
    for (FTerArmorShieldVisual& Visual : ShieldVisuals)
    {
        if (Visual.Model) Visual.Model->RemoveAllFieldValueChangedDelegates(this);
    }
    ShieldVisuals.Reset();
}

void UTerArmorInfoWidget::RebuildShieldImages()
{
    ClearShieldBindings();
    if (!ShieldRow || !ViewModel || !WidgetTree) return;
    ShieldRow->ClearChildren();
    const auto Changed = INotifyFieldValueChanged::FFieldValueChangedDelegate::CreateUObject(
        this, &ThisClass::HandleModelChanged);
    for (UTerArmorShieldViewModel* Model : ViewModel->Shields)
    {
        if (!IsValid(Model)) continue;
        // BP 기본값을 모델에 반영하여 이미지와 머티리얼이 같은 색상을 사용한다.
        const FLinearColor& Color = Model->ArmorType == ETerArmorShieldType::SkillShield
            ? SkillShieldColor : Model->ArmorType == ETerArmorShieldType::HardShield
            ? HardShieldColor : WeakShieldColor;
        Model->SetShieldColor(Color);
        FTerArmorShieldVisual& Visual = ShieldVisuals.AddDefaulted_GetRef();
        Visual.Model = Model;
        Visual.Image = WidgetTree->ConstructWidget<UImage>();
        USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>();
        Size->SetWidthOverride(FMath::Max(1.0, ShieldIconSize.X));
        Size->SetHeightOverride(FMath::Max(1.0, ShieldIconSize.Y));
        Size->AddChild(Visual.Image);
        ShieldRow->AddChildToHorizontalBox(Size)->SetPadding(
            FMargin(FMath::Max(0.0f, ShieldIconGap) * 0.5f, 0.0f));
        if (ShieldMaterial)
        {
            Visual.Material = UMaterialInstanceDynamic::Create(ShieldMaterial, this);
            Visual.Image->SetBrushFromMaterial(Visual.Material);
        }
        Model->AddFieldValueChangedDelegate(
            UTerArmorShieldViewModel::FFieldNotificationClassDescriptor::bBroken, Changed);
        Model->AddFieldValueChangedDelegate(
            UTerArmorShieldViewModel::FFieldNotificationClassDescriptor::DissolveAmount, Changed);
        Model->AddFieldValueChangedDelegate(
            UTerArmorShieldViewModel::FFieldNotificationClassDescriptor::ShieldColor, Changed);
        RefreshShieldImage(Visual);
    }
}

void UTerArmorInfoWidget::RefreshShieldImage(FTerArmorShieldVisual& Visual)
{
    if (!Visual.Model || !Visual.Image) return;
    UTexture2D* Texture = Visual.Model->bBroken ? BrokenShieldImage : IntactShieldImage;
    if (!Texture)
    {
        Texture = IntactShieldImage;
    }
    if (Visual.Material)
    {
        Visual.Material->SetTextureParameterValue(TEXT("ShieldTexture"), Texture);
        Visual.Material->SetVectorParameterValue(TEXT("ShieldColor"), Visual.Model->ShieldColor);
        Visual.Material->SetScalarParameterValue(TEXT("DissolveAmount"),
            Visual.Model->DissolveAmount);
        Visual.Image->SetColorAndOpacity(FLinearColor::White);
    }
    else
    {
        // 머티리얼 미지정 시에는 이미지를 페이드한다. 실제 디졸브는 UI 머티리얼에서 처리한다.
        Visual.Image->SetBrushFromTexture(Texture);
        Visual.Image->SetColorAndOpacity(Visual.Model->ShieldColor);
        Visual.Image->SetRenderOpacity(1.0f - Visual.Model->DissolveAmount);
    }
    Visual.Image->SetVisibility(Texture ? ESlateVisibility::HitTestInvisible
        : ESlateVisibility::Hidden);
}
