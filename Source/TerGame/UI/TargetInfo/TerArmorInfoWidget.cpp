#include "UI/TargetInfo/TerArmorInfoWidget.h"

#include "Components/DynamicEntryBox.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "Curves/CurveFloat.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UI/Viewmodel/TerArmorInfoViewModel.h"
#include "UI/Viewmodel/TerTargetInfoViewModel.h"
#include "UI/Foundation/TerHUDAnimationLibrary.h"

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
    RestoreSignalLossColor();
    ClearShieldBindings();
    GaugeVisuals.Reset();
    DisplayedArmor = -1.0f;
    GaugeTransitionElapsed = -1.0f;
    if (ViewModel)
    {
        ViewModel->RemoveAllFieldValueChangedDelegates(this);
    }
    bViewModelDelegatesBound = false;
    Super::NativeDestruct();
}

void UTerArmorInfoWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
    DeltaTime = UTerHUDAnimationLibrary::GetHUDDeltaSeconds(this);
    Super::NativeTick(Geometry, DeltaTime);
    UpdateGaugeTransition(DeltaTime);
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
    if (!Name || !HorizontalName) return;
    VerticalInfoPanel = Vertical;
    VerticalArmorName = Name;
    ArmorInfo = Cast<UTextBlock>(Vertical->GetWidgetFromName(TEXT("ArmorInfo")));
    VerticalShieldEntries = Entries;
    HorizontalLayout = Horizontal;
    HorizontalArmorName = HorizontalName;
    HorizontalShieldEntries = HorizontalEntries;
    InfoPanel = Vertical;
    ArmorName = Name;
    ShieldEntries = Entries;
    Horizontal->SetVisibility(ESlateVisibility::Collapsed);
    UpdateGaugeVisibility();
}

void UTerArmorInfoWidget::BindArmorProgressBars(UWidget* VerticalContainer, UProgressBar* VerticalBar,
    UWidget* HorizontalContainer, UProgressBar* HorizontalBar)
{
    VerticalGaugeContainer = VerticalContainer;
    HorizontalGaugeContainer = HorizontalContainer;
    VerticalProgressBar = VerticalBar;
    HorizontalProgressBar = HorizontalBar;
    UpdateGaugeVisibility();
    RefreshGaugeFill();
}

void UTerArmorInfoWidget::SetGaugeDisplay(ETerArmorGaugeDisplay Display)
{
    if (GaugeDisplay == Display) return;
    GaugeDisplay = Display;
    // 모드 전환에서만 이전 엔트리를 비운다. 보간 중이면 현재 표시량을 그대로 이어간다.
    if (VerticalShieldEntries) VerticalShieldEntries->Reset();
    if (HorizontalShieldEntries) HorizontalShieldEntries->Reset();
    UpdateGaugeVisibility();
    RebuildGaugeWidgets();
}

void UTerArmorInfoWidget::UpdateGaugeVisibility()
{
    const bool bIcons = GaugeDisplay == ETerArmorGaugeDisplay::Icons;
    const ESlateVisibility IconVisibility = bIcons
        ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed;
    const ESlateVisibility BarVisibility = bIcons
        ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible;
    if (VerticalShieldEntries) VerticalShieldEntries->SetVisibility(IconVisibility);
    if (HorizontalShieldEntries) HorizontalShieldEntries->SetVisibility(IconVisibility);
    if (VerticalGaugeContainer) VerticalGaugeContainer->SetVisibility(BarVisibility);
    if (HorizontalGaugeContainer) HorizontalGaugeContainer->SetVisibility(BarVisibility);
}

bool UTerArmorInfoWidget::SetCompactLayout(bool bCompact)
{
    if (bCompact == bHorizontalLayoutActive) return true;
    UWidget* NextPanel = bCompact ? HorizontalLayout.Get() : VerticalInfoPanel.Get();
    UTextBlock* NextName = bCompact ? HorizontalArmorName.Get() : VerticalArmorName.Get();
    UDynamicEntryBox* NextEntries = bCompact
        ? HorizontalShieldEntries.Get() : VerticalShieldEntries.Get();
    if (!InfoPanel || !NextPanel || !NextName) return false;
    RestoreSignalLossColor();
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

// 파괴된 아머의 안내는 일반 배치 시계와 분리하고 현재 패널 위치에서 끝까지 표시한다.

float UTerArmorInfoWidget::GetTextRevealDuration(bool bScanInfo) const
{
    return !bScanInfo && SignalLossElapsed >= 0.0f
        ? FMath::Max(0.0f, SignalLossRevealDuration) : Super::GetTextRevealDuration(bScanInfo);
}

bool UTerArmorInfoWidget::UpdateSignalLoss(float DeltaTime)
{
    if (!ViewModel || !ViewModel->bDepleted)
    {
        if (SignalLossElapsed >= 0.0f || bSignalLossCollapsed)
        {
            RestoreSignalLossColor();
            SignalLossElapsed = -1.0f;
            bSignalLossCollapsed = false;
            SetRenderOpacity(1.0f);
            SetVisibility(ESlateVisibility::SelfHitTestInvisible);
            if (HUDRoot) HUDRoot->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
            SetInfoText(ArmorName, ViewModel ? ViewModel->DisplayName : FText::GetEmpty(), 0);
            ResetTextReveal();
        }
        return false;
    }
    // 처음부터 파괴된 대상이나 한 번도 배치되지 않은 패널은 화면 원점에 안내를 만들지 않는다.
    if (bSignalLossCollapsed || !bHasInfoPosition || !InfoPanel || !ArmorName)
    {
        CollapseSignalLoss();
        return true;
    }
    if (SignalLossElapsed < 0.0f)
    {
        SignalLossElapsed = 0.0f;
        ResetTextReveal();
        SetInfoText(ArmorName, SignalLossText, 0);
    }
    else
    {
        SignalLossElapsed += FMath::Max(0.0f, DeltaTime);
    }
    if (SignalLossColorTarget.Get() != ArmorName)
    {
        RestoreSignalLossColor();
        SignalLossColorTarget = ArmorName;
        SignalLossOriginalColor = ArmorName->GetColorAndOpacity();
    }
    ArmorName->SetColorAndOpacity(FSlateColor(SignalLossColor));
    bTargetInfoEnabled = true;
    bToggleAnimating = false;
    MarkerPhase = ETerTargetMarkerPhase::Settled;
    LeaderAlpha = 0.0f;
    InfoLineProgress = 0.0f;
    InfoRevealPhase = EInfoRevealPhase::Complete;
    InfoPanel->SetVisibility(ESlateVisibility::HitTestInvisible);
    InfoPanel->SetRenderOpacity(1.0f);
    SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    TextRevealElapsed = SignalLossElapsed;
    bTextRevealStarted = true;
    UpdateTextReveal(0.0f);
    const float RevealEnd = FMath::Max(GetTextRevealDuration() + FMath::Max(0.0f,
        TextCompleteBlinkDuration), FMath::Max(0.0f, TextAppearBlinkDuration)
        + (TextAppearBlinkDuration > 0.0f ? FMath::Max(0.0f, TextAppearGlyphDelay) : 0.0f));
    const float FadeElapsed = SignalLossElapsed - RevealEnd - FMath::Max(0.0f, SignalLossHoldDuration);
    const float Progress = FadeElapsed < 0.0f ? 0.0f : SignalLossFadeDuration > 0.0f
        ? FMath::Clamp(FadeElapsed / SignalLossFadeDuration, 0.0f, 1.0f) : 1.0f;
    const float Opacity = 1.0f - Progress;
    if (GetRenderOpacity() != Opacity) SetRenderOpacity(Opacity);
    if (Progress >= 1.0f) CollapseSignalLoss();
    return true;
}

void UTerArmorInfoWidget::CollapseSignalLoss()
{
    bSignalLossCollapsed = true;
    bTargetInfoEnabled = false;
    bToggleAnimating = false;
    if (InfoPanel) InfoPanel->SetVisibility(ESlateVisibility::Collapsed);
    SetVisibility(ESlateVisibility::Collapsed);
    if (HUDRoot) HUDRoot->SetVisibility(ESlateVisibility::Collapsed);
}

void UTerArmorInfoWidget::RestoreSignalLossColor()
{
    if (UTextBlock* Text = SignalLossColorTarget.Get())
    {
        Text->SetColorAndOpacity(SignalLossOriginalColor);
    }
    SignalLossColorTarget.Reset();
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
        RestoreSignalLossColor();
        if (ViewModel && bViewModelDelegatesBound)
        {
            ViewModel->RemoveAllFieldValueChangedDelegates(this);
        }
        ViewModel = NewViewModel;
        DisplayedArmor = ViewModel->CurrentArmor;
        GaugeTransitionElapsed = -1.0f;
        ViewModel->SetArmorPerCell(ArmorPerCell);
        bViewModelDelegatesBound = false;
        SignalLossElapsed = -1.0f;
        bSignalLossCollapsed = NewViewModel->bDepleted;
        if (!bSignalLossCollapsed)
        {
            SetVisibility(ESlateVisibility::SelfHitTestInvisible);
            if (HUDRoot) HUDRoot->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        }
    }
    if (!bViewModelDelegatesBound)
    {
        const auto Changed = INotifyFieldValueChanged::FFieldValueChangedDelegate::CreateUObject(
            this, &ThisClass::HandleModelChanged);
        ViewModel->AddFieldValueChangedDelegate(
            UTerArmorInfoViewModel::FFieldNotificationClassDescriptor::DisplayName, Changed);
        ViewModel->AddFieldValueChangedDelegate(
            UTerArmorInfoViewModel::FFieldNotificationClassDescriptor::GaugeCellCount, Changed);
        ViewModel->AddFieldValueChangedDelegate(
            UTerArmorInfoViewModel::FFieldNotificationClassDescriptor::CurrentArmor, Changed);
        ViewModel->AddFieldValueChangedDelegate(
            UTerArmorInfoViewModel::FFieldNotificationClassDescriptor::ArmorPerCell, Changed);
        ViewModel->AddFieldValueChangedDelegate(
            UTerArmorInfoViewModel::FFieldNotificationClassDescriptor::MaxArmor, Changed);
        bViewModelDelegatesBound = true;
    }
    HandleModelChanged(ViewModel, {});
}

void UTerArmorInfoWidget::HandleModelChanged(UObject* Object, UE::FieldNotification::FFieldId Field)
{
    if (ViewModel && Object == ViewModel)
    {
        if (ArmorInfo && (!Field.IsValid()
            || Field == UTerArmorInfoViewModel::FFieldNotificationClassDescriptor::CurrentArmor
            || Field == UTerArmorInfoViewModel::FFieldNotificationClassDescriptor::MaxArmor))
        {
            // MVVM 변경 알림에서만 원문을 갱신하고 표시·복호화는 기존 공통 텍스트 경로에 맡긴다.
            SetInfoText(ArmorInfo, FText::Format(NSLOCTEXT("TerTargetInfo", "ArmorValue", "{0} / {1}"),
                FText::AsNumber(ViewModel->CurrentArmor), FText::AsNumber(ViewModel->MaxArmor)), 1);
        }
        if (!Field.IsValid()
            || Field == UTerArmorInfoViewModel::FFieldNotificationClassDescriptor::MaxArmor)
        {
            ApplyArmorGaugeMaximum(ViewModel->MaxArmor);
        }
        if (Field == UTerArmorInfoViewModel::FFieldNotificationClassDescriptor::CurrentArmor)
        {
            StartGaugeTransition();
            return;
        }
        if (Field == UTerArmorInfoViewModel::FFieldNotificationClassDescriptor::ArmorPerCell
            || Field == UTerArmorInfoViewModel::FFieldNotificationClassDescriptor::MaxArmor)
        {
            RefreshGaugeFill();
            return;
        }
        if (ArmorName)
        {
            SetInfoText(ArmorName, ViewModel->bDepleted && SignalLossElapsed >= 0.0f
                ? SignalLossText : ViewModel->DisplayName, 0);
        }
        if (!Field.IsValid()
            || Field == UTerArmorInfoViewModel::FFieldNotificationClassDescriptor::GaugeCellCount)
        {
            RebuildGaugeWidgets();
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

void UTerArmorInfoWidget::RebuildGaugeWidgets()
{
    ClearShieldBindings();
    GaugeVisuals.Reset();
    if (ShieldEntries) ShieldEntries->Reset();
    if (!ViewModel) return;
    if (GaugeTransitionElapsed < 0.0f) DisplayedArmor = ViewModel->CurrentArmor;
    if (GaugeDisplay == ETerArmorGaugeDisplay::ProgressBar)
    {
        RefreshGaugeFill();
        return;
    }
    if (!ShieldEntries) return;
    GaugeVisuals.Reserve(ViewModel->GaugeCellCount);
    for (int32 Index = 0; Index < ViewModel->GaugeCellCount; ++Index)
    {
        FTerArmorGaugeVisual& Visual = GaugeVisuals.AddDefaulted_GetRef();
        Visual.Widget = ShieldEntries->CreateEntry();
    }
    RefreshGaugeFill();
}

int32 UTerArmorInfoWidget::RefreshGaugeFill()
{
    if (!ViewModel) return 0;
    if (GaugeDisplay == ETerArmorGaugeDisplay::ProgressBar)
    {
        UProgressBar* Bar = bHorizontalLayoutActive ? HorizontalProgressBar : VerticalProgressBar;
        const float Ratio = ViewModel->MaxArmor > 0.0f
            ? FMath::Clamp(DisplayedArmor / ViewModel->MaxArmor, 0.0f, 1.0f) : 0.0f;
        if (!Bar || Bar->GetPercent() == Ratio) return 0;
        Bar->SetPercent(Ratio);
        return 1;
    }
    int32 Updates = 0;
    for (int32 Index = 0; Index < GaugeVisuals.Num(); ++Index)
    {
        FTerArmorGaugeVisual& Visual = GaugeVisuals[Index];
        const float Ratio = FMath::Clamp(
            (DisplayedArmor - Index * ViewModel->ArmorPerCell) / ViewModel->ArmorPerCell, 0.0f, 1.0f);
        if (!Visual.Widget || Visual.FillRatio == Ratio) continue;
        Visual.FillRatio = Ratio;
        ApplyArmorGaugeCell(Visual.Widget, Ratio);
        ++Updates;
    }
    return Updates;
}

void UTerArmorInfoWidget::StartGaugeTransition()
{
    if (!ViewModel) return;
    if (DisplayedArmor < 0.0f) DisplayedArmor = ViewModel->CurrentArmor;
    GaugeStartArmor = DisplayedArmor;
    GaugeTargetArmor = ViewModel->CurrentArmor;
    GaugeTransitionElapsed = GaugeStartArmor != GaugeTargetArmor ? 0.0f : -1.0f;
    if (GaugeFillDuration <= 0.0f) UpdateGaugeTransition(0.0f);
}

void UTerArmorInfoWidget::UpdateGaugeTransition(float DeltaTime)
{
    if (GaugeTransitionElapsed < 0.0f || !ViewModel) return;
    GaugeTransitionElapsed += FMath::Max(0.0f, DeltaTime);
    const float Time = GaugeFillDuration > 0.0f
        ? FMath::Min(GaugeTransitionElapsed / GaugeFillDuration, 1.0f) : 1.0f;
    const float Alpha = GaugeFillCurve && Time < 1.0f
        ? FMath::Clamp(GaugeFillCurve->GetFloatValue(Time), 0.0f, 1.0f) : Time;
    // 전체 아머 표시량을 보간하므로 여러 칸이 줄어도 오른쪽부터 연속해서 잘린다.
    DisplayedArmor = FMath::Lerp(GaugeStartArmor, GaugeTargetArmor, Alpha);
    if (Time >= 1.0f) GaugeTransitionElapsed = -1.0f;
    RefreshGaugeFill();
}

void UTerArmorInfoWidget::ClearShieldBindings()
{
    for (FTerArmorShieldVisual& Visual : ShieldVisuals)
    {
        if (Visual.Model) Visual.Model->RemoveAllFieldValueChangedDelegates(this);
    }
    ShieldVisuals.Reset();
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
        Visual.Image->SetRenderOpacity(1.0f);
    }
    else
    {
        // 별도 텍스처가 없으면 아이콘 BP의 브러시를 유지하고 불투명도만 갱신한다.
        if (Texture) Visual.Image->SetBrushFromTexture(Texture);
        Visual.Image->SetColorAndOpacity(Visual.Model->ShieldColor);
        Visual.Image->SetRenderOpacity(1.0f - Visual.Model->DissolveAmount);
    }
    Visual.Image->SetVisibility(Visual.Image->GetBrush().GetResourceObject()
        ? ESlateVisibility::HitTestInvisible
        : ESlateVisibility::Hidden);
}
