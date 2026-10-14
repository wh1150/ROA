#include "UI/TargetInfo/TerArmorInfoWidget.h"

#include "Blueprint/WidgetTree.h"
#include "CommonTextBlock.h"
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
#include "UI/Viewmodel/TerArmorInfoViewModel.h"
#include "UI/Viewmodel/TerTargetInfoViewModel.h"
#include "UObject/ConstructorHelpers.h"

// --- Widget 생명주기 ---------------------------------------------------------------------------------

UTerArmorInfoWidget::UTerArmorInfoWidget(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    InfoKind = ETerTargetInfoKind::Armor;
    static ConstructorHelpers::FClassFinder<UCommonTextStyle> TextStyle(
        TEXT("/Game/Ter/UI/Style/CTS_BodySmall"));
    ArmorNameTextStyle = TextStyle.Class;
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
        UCommonTextBlock* CommonArmorName = WidgetTree->ConstructWidget<UCommonTextBlock>(
            UCommonTextBlock::StaticClass(), TEXT("ArmorName"));
        CommonArmorName->SetStyle(ArmorNameTextStyle);
        ArmorName = CommonArmorName;
        ShieldRow = WidgetTree->ConstructWidget<UHorizontalBox>(
            UHorizontalBox::StaticClass(), TEXT("ShieldRow"));
        Content->AddChildToVerticalBox(ArmorName);
        Content->AddChildToVerticalBox(ShieldRow);
    }
    return Super::RebuildWidget();
}

void UTerArmorInfoWidget::NativeConstruct()
{
    Super::NativeConstruct();
    if (!ViewModel)
    {
        SetArmorViewModel(NewObject<UTerArmorInfoViewModel>(this));
    }
    else
    {
        HandleModelChanged(ViewModel, {});
    }
}

void UTerArmorInfoWidget::NativeDestruct()
{
    ClearShieldBindings();
    if (ViewModel)
    {
        ViewModel->RemoveAllFieldValueChangedDelegates(this);
    }
    bViewModelDelegatesBound = false;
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

// 정보 패널의 세로·가로 배치

bool UTerArmorInfoWidget::SetCompactLayout(bool bCompact)
{
    if (HorizontalLayoutClass || bHorizontalLayoutActive) return SetDesignedLayout(bCompact);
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
        NameSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
        NameSlot->SetHorizontalAlignment(HAlign_Left);
        NameSlot->SetVerticalAlignment(VAlign_Center);
        NameSlot->SetPadding(FMargin(0.0f, 0.0f, FMath::Max(0.0f, CompactNameGap), 0.0f));
        UHorizontalBoxSlot* ShieldSlot = CompactRow->AddChildToHorizontalBox(ShieldRow);
        ShieldSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
        ShieldSlot->SetHorizontalAlignment(HAlign_Left);
        ShieldSlot->SetVerticalAlignment(VAlign_Center);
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

bool UTerArmorInfoWidget::SetDesignedLayout(bool bHorizontal)
{
    if (bHorizontal == bHorizontalLayoutActive) return true;
    UOverlay* Host = InfoPanel ? Cast<UOverlay>(InfoPanel->GetParent()) : nullptr;
    UOverlaySlot* PreviousSlot = InfoPanel ? Cast<UOverlaySlot>(InfoPanel->Slot) : nullptr;
    if (!Host || !PreviousSlot || !ArmorName || !ShieldRow) return false;
    if (bHorizontal && !HorizontalLayout)
    {
        // 템플릿 WBP는 화면에 등록하지 않는다. 마커·연출·쉴드 모델은 원래 HUD가 담당한다.
        HorizontalLayout = CreateWidget<UTerArmorInfoWidget>(
            GetOwningPlayer(), HorizontalLayoutClass);
        if (!HorizontalLayout || !HorizontalLayout->WidgetTree) return false;
        HorizontalLayout->InfoPanel = HorizontalLayout->WidgetTree->FindWidget(TEXT("InfoContent"));
        if (!HorizontalLayout->InfoPanel || !HorizontalLayout->ArmorName
            || !HorizontalLayout->ShieldRow)
        {
            HorizontalLayout = nullptr;
            return false;
        }
    }
    UWidget* NextPanel = bHorizontal ? HorizontalLayout->InfoPanel.Get() : VerticalInfoPanel.Get();
    if (!NextPanel) return false;
    if (bHorizontal)
    {
        VerticalInfoPanel = InfoPanel;
        VerticalArmorName = ArmorName;
        VerticalShieldRow = ShieldRow;
    }
    const FWidgetTransform Transform = InfoPanel->GetRenderTransform();
    const ESlateVisibility PanelVisibility = InfoPanel->GetVisibility();
    const float Opacity = InfoPanel->GetRenderOpacity();
    const FMargin PanelPadding = PreviousSlot->GetPadding();
    const EHorizontalAlignment Horizontal = PreviousSlot->GetHorizontalAlignment();
    const EVerticalAlignment Vertical = PreviousSlot->GetVerticalAlignment();
    const FVector2D Pivot = InfoPanel->GetRenderTransformPivot();
    UTextBlock* PreviousName = ArmorName;
    InfoPanel->RemoveFromParent();
    NextPanel->RemoveFromParent();
    InfoPanel = NextPanel;
    ArmorName = bHorizontal ? HorizontalLayout->ArmorName : VerticalArmorName;
    ShieldRow = bHorizontal ? HorizontalLayout->ShieldRow : VerticalShieldRow;
    UOverlaySlot* PanelSlot = Host->AddChildToOverlay(InfoPanel);
    PanelSlot->SetPadding(PanelPadding);
    PanelSlot->SetHorizontalAlignment(Horizontal);
    PanelSlot->SetVerticalAlignment(Vertical);
    InfoPanel->SetRenderTransform(Transform);
    InfoPanel->SetRenderTransformPivot(Pivot);
    InfoPanel->SetVisibility(PanelVisibility);
    InfoPanel->SetRenderOpacity(Opacity);
    bHorizontalLayoutActive = bHorizontal;
    // 복호화 시드와 진행 시계를 보존하여 레이아웃 교체가 타이포그래피를 재시작하지 않는다.
    for (FTerTargetTextLine& Line : TextLines)
    {
        if (Line.Widget != PreviousName) continue;
        ArmorName->SetText(PreviousName->GetText());
        Line.Widget = ArmorName;
        Line.GlyphLayout.Reset();
    }
    if (ViewModel) HandleModelChanged(ViewModel, {});
    LastTextShuffleStep = INDEX_NONE;
    UpdateTextReveal(0.0f);
    ForceLayoutPrepass();
    return true;
}

const UTerArmorInfoWidget* UTerArmorInfoWidget::GetShieldAppearance() const
{
    return bHorizontalLayoutActive && HorizontalLayout ? HorizontalLayout.Get() : this;
}

void UTerArmorInfoWidget::HandleInfoChanged()
{
    UTerTargetInfoViewModel* Target = GetLockOnTarget();
    if (Target && Target->ArmorViewModels.IsValidIndex(ArmorIndex))
    {
        SetArmorViewModel(Target->ArmorViewModels[ArmorIndex]);
    }
    Super::HandleInfoChanged();
}

// --- ViewModel → View 네이티브 FieldNotify 바인딩 -------------------------------------------------------

void UTerArmorInfoWidget::SetArmorViewModel(UTerArmorInfoViewModel* NewViewModel)
{
    if (!NewViewModel)
    {
        return;
    }
    if (ViewModel != NewViewModel)
    {
        if (ViewModel && bViewModelDelegatesBound)
        {
            ViewModel->RemoveAllFieldValueChangedDelegates(this);
        }
        ViewModel = NewViewModel;
        bViewModelDelegatesBound = false;
    }
    if (!bViewModelDelegatesBound)
    {
        const auto Changed = INotifyFieldValueChanged::FFieldValueChangedDelegate::CreateUObject(
            this, &ThisClass::HandleModelChanged);
        ViewModel->AddFieldValueChangedDelegate(
            UTerArmorInfoViewModel::FFieldNotificationClassDescriptor::DisplayName, Changed);
        ViewModel->AddFieldValueChangedDelegate(
            UTerArmorInfoViewModel::FFieldNotificationClassDescriptor::Shields, Changed);
        bViewModelDelegatesBound = true;
    }
    HandleModelChanged(ViewModel, {});
}

void UTerArmorInfoWidget::HandleModelChanged(UObject* Object, UE::FieldNotification::FFieldId Field)
{
    if (ViewModel && Object == ViewModel)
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
    const UTerArmorInfoWidget* Appearance = GetShieldAppearance();
    const float IconWidth = static_cast<float>(FMath::Max(1.0, Appearance->ShieldIconSize.X));
    const float IconHeight = static_cast<float>(FMath::Max(1.0, Appearance->ShieldIconSize.Y));
    const float HalfGap = FMath::Max(0.0f, Appearance->ShieldIconGap) * 0.5f;
    ShieldVisuals.Reserve(ViewModel->Shields.Num());
    const auto Changed = INotifyFieldValueChanged::FFieldValueChangedDelegate::CreateUObject(
        this, &ThisClass::HandleModelChanged);
    for (UTerArmorShieldViewModel* Model : ViewModel->Shields)
    {
        if (!IsValid(Model)) continue;
        // BP 기본값을 모델에 반영하여 이미지와 머티리얼이 같은 색상을 사용한다.
        const FLinearColor& Color = Model->ArmorType == ETerArmorShieldType::SkillShield
            ? Appearance->SkillShieldColor : Model->ArmorType == ETerArmorShieldType::HardShield
            ? Appearance->HardShieldColor : Appearance->WeakShieldColor;
        Model->SetShieldColor(Color);
        FTerArmorShieldVisual& Visual = ShieldVisuals.AddDefaulted_GetRef();
        Visual.Model = Model;
        Visual.Image = WidgetTree->ConstructWidget<UImage>();
        USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>();
        Size->SetWidthOverride(IconWidth);
        Size->SetHeightOverride(IconHeight);
        Size->AddChild(Visual.Image);
        UHorizontalBoxSlot* ShieldIconSlot = ShieldRow->AddChildToHorizontalBox(Size);
        ShieldIconSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
        ShieldIconSlot->SetHorizontalAlignment(HAlign_Center);
        ShieldIconSlot->SetVerticalAlignment(VAlign_Center);
        ShieldIconSlot->SetPadding(FMargin(HalfGap, 0.0f));
        if (Appearance->ShieldMaterial)
        {
            Visual.Material = UMaterialInstanceDynamic::Create(Appearance->ShieldMaterial, this);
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
    const UTerArmorInfoWidget* Appearance = GetShieldAppearance();
    UTexture2D* Texture = Visual.Model->bBroken
        ? Appearance->BrokenShieldImage : Appearance->IntactShieldImage;
    if (!Texture) Texture = Appearance->IntactShieldImage;
    if (Visual.Material)
    {
        // FieldNotify가 반복되어도 같은 파라미터 이름을 다시 생성하지 않는다.
        static const FName TextureParameter(TEXT("ShieldTexture"));
        static const FName ColorParameter(TEXT("ShieldColor"));
        static const FName DissolveParameter(TEXT("DissolveAmount"));
        Visual.Material->SetTextureParameterValue(TextureParameter, Texture);
        Visual.Material->SetVectorParameterValue(ColorParameter, Visual.Model->ShieldColor);
        Visual.Material->SetScalarParameterValue(DissolveParameter,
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
