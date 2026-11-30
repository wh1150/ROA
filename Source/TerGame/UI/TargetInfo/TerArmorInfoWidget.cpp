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
#include "UI/Foundation/TerGlitchBreakBox.h"
#include "UI/Foundation/TerUIEffectLibrary.h"
#include "UI/TargetInfo/TerTargetInfoGaugeWidget.h"
#include "UI/TargetInfo/TerTargetInfoProfile.h"

// 위젯 생명주기

UTerArmorInfoWidget::UTerArmorInfoWidget(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    InfoKind = ETerTargetInfoKind::Armor;
}

void UTerArmorInfoWidget::NativeConstruct()
{
    BindArmorEntry();
    Super::NativeConstruct();
    // 같은 위젯의 재사용에서도 BP가 Manual ViewModel을 다시 주입한다.
    SetArmorViewModel(ViewModel ? ViewModel.Get() : NewObject<UTerArmorInfoViewModel>(this));
}

void UTerArmorInfoWidget::NativeDestruct()
{
    RestoreSignalLossColor();
    ClearShieldBindings();
    GaugeVisuals.Reset();
    DisplayedArmor = -1.0f;
    GaugeTransitionElapsed = -1.0f;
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

// 아머 행 바인딩과 게이지 표시 방식

void UTerArmorInfoWidget::BindArmorEntry()
{
    if (!ArmorEntry || ArmorName) return;
    ArmorName = Cast<UTextBlock>(ArmorEntry->GetWidgetFromName(TEXT("ArmorName")));
    ShieldEntries = Cast<UDynamicEntryBox>(ArmorEntry->GetWidgetFromName(TEXT("ShieldEntries")));
    ArmorGauge = Cast<UTerTargetInfoGaugeWidget>(ArmorEntry->GetWidgetFromName(TEXT("ArmorGauge")));
    ArmorInfo = Cast<UTextBlock>(ArmorEntry->GetWidgetFromName(TEXT("ArmorInfo")));
    InfoPanel = ArmorEntry;
    UpdateGaugeVisibility();
    RefreshGaugeWidth();
}

void UTerArmorInfoWidget::SetGaugeDisplay(ETerArmorGaugeDisplay Display)
{
    if (GaugeDisplay == Display) return;
    GaugeDisplay = Display;
    // 모드 전환에서만 이전 엔트리를 비운다. 보간 중이면 현재 표시량을 그대로 이어간다.
    if (ShieldEntries) ShieldEntries->Reset();
    UpdateGaugeVisibility();
    RebuildGaugeWidgets();
}

void UTerArmorInfoWidget::UpdateGaugeVisibility()
{
    const bool bIcons = GaugeDisplay == ETerArmorGaugeDisplay::Icons;
    if (ShieldEntries) ShieldEntries->SetVisibility(bIcons
        ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
    if (ArmorGauge) ArmorGauge->SetVisibility(bIcons
        ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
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
    if (ArmorInfo && ArmorInfo != ArmorName && !SignalLossValueVisibility.IsSet())
    {
        SignalLossValueVisibility = ArmorInfo->GetVisibility();
        ArmorInfo->SetVisibility(ESlateVisibility::Hidden);
    }
    bTargetInfoEnabled = true;
    bToggleAnimating = false;
    MarkerPhase = ETerTargetMarkerPhase::Settled;
    const UTerGlitchBreakBox* BreakBox = GetGaugeBreakBox();
    const bool bBreakPlaying = BreakBox && BreakBox->IsBreakPlaying();
    const bool bOnLeaderPanel = ArmorDockPhase == EArmorDockPhase::Leader && !bInfoFallback;
    if (!bBreakPlaying && !bOnLeaderPanel)
    {
        LeaderAlpha = 0.0f;
        InfoLineProgress = 0.0f;
    }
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
    const FTerTargetInfoScanSequence& Sequence = *GetScanSequence();
    const bool bCombinedBesideBone = Sequence.ArmorPlacement == ETerTargetInfoArmorPlacement::Combined
        && Sequence.SignalLossPlacement == ETerArmorSignalLossPlacement::BesideBone;
    const float BlinkDuration = bCombinedBesideBone ? FMath::Max(0.0f, SignalLossExitBlinkDuration) : 0.0f;
    const float ExitStart = RevealEnd + FMath::Max(0.0f, SignalLossHoldDuration);
    if (bBreakPlaying && SignalLossElapsed >= ExitStart)
    {
        // --- 설정된 유지 시간이 짧아도 글리치가 끝날 때까지 행을 표시한다.
        SignalLossElapsed = ExitStart;
        return true;
    }
    const float ExitElapsed = SignalLossElapsed - ExitStart;
    if (ExitElapsed >= 0.0f && ExitElapsed < BlinkDuration)
    {
        UTerUIEffectLibrary::ApplyOpacity(this,
            UTerUIEffectLibrary::GetToggleBlink(ExitElapsed / BlinkDuration, SignalLossExitBlinkCount, false));
        return true;
    }

    const float FadeElapsed = ExitElapsed - BlinkDuration;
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
    if (ArmorInfo && SignalLossValueVisibility.IsSet())
    {
        ArmorInfo->SetVisibility(SignalLossValueVisibility.GetValue());
    }
    SignalLossValueVisibility.Reset();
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
        ViewModel = NewViewModel;
        if (UTerGlitchBreakBox* Box = GetGaugeBreakBox()) Box->ResetBreak();
        DisplayedArmor = ViewModel->CurrentArmor;
        GaugeTransitionElapsed = -1.0f;
        ViewModel->SetArmorPerCell(ArmorPerCell);
        SignalLossElapsed = -1.0f;
        bSignalLossCollapsed = NewViewModel->bDepleted;
        if (!bSignalLossCollapsed)
        {
            SetVisibility(ESlateVisibility::SelfHitTestInvisible);
            if (HUDRoot) HUDRoot->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        }
    }
    OnArmorViewModelChanged(ViewModel);
}

void UTerArmorInfoWidget::HandleModelChanged(UObject* Object, UE::FieldNotification::FFieldId Field)
{
    for (FTerArmorShieldVisual& Visual : ShieldVisuals)
    {
        if (Visual.Model == Object)
        {
            RefreshShieldImage(Visual);
            return;
        }
    }
}

void UTerArmorInfoWidget::SetArmorDisplayName(FText Text)
{
    SetInfoText(ArmorName, ViewModel && ViewModel->bDepleted && SignalLossElapsed >= 0.0f
        ? SignalLossText : Text, 0);
}

void UTerArmorInfoWidget::SetArmorValueText(FText Text)
{
    SetInfoText(ArmorInfo, Text, 1);
}

void UTerArmorInfoWidget::RefreshGaugeWidth()
{
    if (!ArmorGauge) return;

    const FTerTargetInfoScanSequence* Sequence = GetScanSequence();
    ArmorGauge->SetGaugeWidthRange(ArmorDockPhase == EArmorDockPhase::Leader
        ? Sequence->LockOnArmorWidthRange : Sequence->DockedArmorWidthRange);
    if (ViewModel) ArmorGauge->SetGaugeMaximum(ViewModel->MaxArmor);
}

void UTerArmorInfoWidget::SetArmorGaugeMaximum(float Value)
{
    RefreshGaugeWidth();
    if (ArmorGauge) ArmorGauge->SetGaugeMaximum(Value);
    RefreshGaugeFill();
}

void UTerArmorInfoWidget::SetArmorGaugeCellCount(int32 Count)
{
    RebuildGaugeWidgets();
}

void UTerArmorInfoWidget::SetArmorGaugeUnit(float Value)
{
    RefreshGaugeFill();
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
        UProgressBar* Bar = ArmorGauge ? ArmorGauge->GetBar() : nullptr;
        // --- CurrentArmor 알림은 bDepleted 갱신보다 먼저 올 수 있다.
        if (ViewModel->CurrentArmor <= 0.0f)
        {
            if (const UTerGlitchBreakBox* Box = GetGaugeBreakBox(); Box && Box->IsBreakPlaying()) return 0;
        }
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

void UTerArmorInfoWidget::SetArmorGaugeValue(float Value)
{
    if (DisplayedArmor < 0.0f) DisplayedArmor = Value;
    // 0보다 크던 아머가 0이 되면 줄어들기 전 바 모습을 글리치로 지운다. 다시 차오르면 원래대로 보인다.
    if (GaugeDisplay == ETerArmorGaugeDisplay::ProgressBar)
    {
        if (UTerGlitchBreakBox* Box = GetGaugeBreakBox())
        {
            if (Value <= 0.0f && DisplayedArmor > 0.0f) Box->PlayBreak();
            else if (Value > 0.0f) Box->ResetBreak();
        }
    }
    GaugeStartArmor = DisplayedArmor;
    GaugeTargetArmor = Value;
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

UTerGlitchBreakBox* UTerArmorInfoWidget::GetGaugeBreakBox() const
{
    return ArmorGauge ? UTerGlitchBreakBox::FindGlitchBreakBox(ArmorGauge->GetBar()) : nullptr;
}
