#include "UI/TargetInfo/TerArmorInfoWidget.h"

#include "Components/DynamicEntryBox.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UI/Viewmodel/TerArmorInfoViewModel.h"
#include "UI/Viewmodel/TerTargetInfoViewModel.h"

// 위젯 생명주기

UTerArmorInfoWidget::UTerArmorInfoWidget(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    InfoKind = ETerTargetInfoKind::Armor;
}

void UTerArmorInfoWidget::NativeConstruct()
{
    InitializeArmorLayouts();
    Super::NativeConstruct();
    // Destruct에서 해제한 구독은 같은 위젯을 다시 표시할 때도 복구한다.
    if (!bViewModelDelegatesBound)
    {
        SetArmorViewModel(ViewModel ? ViewModel.Get() : NewObject<UTerArmorInfoViewModel>(this));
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

void UTerArmorInfoWidget::BindArmorLayouts(UUserWidget* Vertical, UUserWidget* Horizontal)
{
    if (!Vertical || !Horizontal || VerticalInfoPanel) return;
    UTextBlock* Name = Cast<UTextBlock>(Vertical->GetWidgetFromName(TEXT("ArmorName")));
    UDynamicEntryBox* Entries = Cast<UDynamicEntryBox>(
        Vertical->GetWidgetFromName(TEXT("ShieldEntries")));
    UTextBlock* HorizontalName = Cast<UTextBlock>(Horizontal->GetWidgetFromName(TEXT("ArmorName")));
    UDynamicEntryBox* HorizontalEntries = Cast<UDynamicEntryBox>(
        Horizontal->GetWidgetFromName(TEXT("ShieldEntries")));
    if (!Name || !Entries || !HorizontalName || !HorizontalEntries) return;
    VerticalInfoPanel = Vertical;
    VerticalArmorName = Name;
    VerticalShieldEntries = Entries;
    HorizontalLayout = Horizontal;
    HorizontalArmorName = HorizontalName;
    HorizontalShieldEntries = HorizontalEntries;
    InfoPanel = Vertical;
    ArmorName = Name;
    ShieldEntries = Entries;
    Horizontal->SetVisibility(ESlateVisibility::Collapsed);
}

bool UTerArmorInfoWidget::SetCompactLayout(bool bCompact)
{
    if (bCompact == bHorizontalLayoutActive) return true;
    UWidget* NextPanel = bCompact ? HorizontalLayout.Get() : VerticalInfoPanel.Get();
    UTextBlock* NextName = bCompact ? HorizontalArmorName.Get() : VerticalArmorName.Get();
    UDynamicEntryBox* NextEntries = bCompact
        ? HorizontalShieldEntries.Get() : VerticalShieldEntries.Get();
    if (!InfoPanel || !NextPanel || !NextName || !NextEntries) return false;
    const FWidgetTransform Transform = InfoPanel->GetRenderTransform();
    const ESlateVisibility PanelVisibility = InfoPanel->GetVisibility();
    const float Opacity = InfoPanel->GetRenderOpacity();
    UTextBlock* PreviousName = ArmorName;
    InfoPanel->SetVisibility(ESlateVisibility::Collapsed);
    InfoPanel = NextPanel;
    ArmorName = NextName;
    ShieldEntries = NextEntries;
    InfoPanel->SetRenderTransform(Transform);
    InfoPanel->SetVisibility(PanelVisibility);
    InfoPanel->SetRenderOpacity(Opacity);
    bHorizontalLayoutActive = bCompact;
    // 부모·슬롯은 유지하고 복호화 중인 문자와 재생 시각만 새 표시 대상에 연결한다.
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

void UTerArmorInfoWidget::HandleInfoChanged()
{
    UTerTargetInfoViewModel* Target = GetLockOnTarget();
    if (Target && Target->ArmorViewModels.IsValidIndex(ArmorIndex))
    {
        SetArmorViewModel(Target->ArmorViewModels[ArmorIndex]);
    }
    Super::HandleInfoChanged();
}

// ViewModel의 FieldNotify 구독과 표시 갱신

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
    if (!ShieldEntries || !ViewModel) return;
    TArray<UTerArmorShieldViewModel*> Models;
    Models.Reserve(ViewModel->Shields.Num());
    for (UTerArmorShieldViewModel* Model : ViewModel->Shields)
    {
        if (!IsValid(Model)) continue;
        const FLinearColor& Color = Model->ArmorType == ETerArmorShieldType::SkillShield
            ? SkillShieldColor : Model->ArmorType == ETerArmorShieldType::HardShield
            ? HardShieldColor : WeakShieldColor;
        Model->SetShieldColor(Color);
        Models.Add(Model);
    }
    // 아이콘 엔트리와 크기·간격은 BP DynamicEntryBox와 엔트리 Designer가 관리한다.
    RebuildShieldWidgets(ShieldEntries, Models);
}

void UTerArmorInfoWidget::BindShieldImage(UTerArmorShieldViewModel* Model, UImage* Image)
{
    if (!IsValid(Model) || !IsValid(Image)) return;
    FTerArmorShieldVisual& Visual = ShieldVisuals.AddDefaulted_GetRef();
    Visual.Model = Model;
    Visual.Image = Image;
    if (ShieldMaterial)
    {
        Visual.Material = UMaterialInstanceDynamic::Create(ShieldMaterial, this);
        Image->SetBrushFromMaterial(Visual.Material);
    }
    const auto Changed = INotifyFieldValueChanged::FFieldValueChangedDelegate::CreateUObject(
        this, &ThisClass::HandleModelChanged);
    Model->AddFieldValueChangedDelegate(
        UTerArmorShieldViewModel::FFieldNotificationClassDescriptor::bBroken, Changed);
    Model->AddFieldValueChangedDelegate(
        UTerArmorShieldViewModel::FFieldNotificationClassDescriptor::DissolveAmount, Changed);
    Model->AddFieldValueChangedDelegate(
        UTerArmorShieldViewModel::FFieldNotificationClassDescriptor::ShieldColor, Changed);
    RefreshShieldImage(Visual);
}

void UTerArmorInfoWidget::RefreshShieldImage(FTerArmorShieldVisual& Visual)
{
    if (!Visual.Model || !Visual.Image) return;
    UTexture2D* Texture = Visual.Model->bBroken
        ? BrokenShieldImage : IntactShieldImage;
    if (!Texture) Texture = IntactShieldImage;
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
