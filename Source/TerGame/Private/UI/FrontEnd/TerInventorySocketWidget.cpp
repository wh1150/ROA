#include "UI/FrontEnd/TerInventorySocketWidget.h"

#include "Components/TextBlock.h"
#include "Components/Image.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UI/Foundation/TerUIEffectLibrary.h"
#include "InputCoreTypes.h"
#include "UI/FrontEnd/TerInventoryItemEntryWidget.h"
#include "UI/FrontEnd/TerInventoryModuleInfoWidget.h"

void UTerInventorySocketWidget::SetCardBackgrounds(const FLinearColor& EquippedBackground,
    TOptional<FLinearColor> SelectedBackground)
{
    EquippedCardBackground = EquippedBackground;
    SelectedCardBackground = SelectedBackground;
    AppliedEquippedColor.Reset();
    RefreshCardColors();
}

void UTerInventorySocketWidget::RefreshCardColors()
{
    if (!ModuleHeader || !EquippedCardBackground.IsSet())
    {
        return;
    }
    const bool bUseEquippedColor = !SelectedCardBackground.IsSet() || PendingPresentation.bEquipped;
    if (AppliedEquippedColor.IsSet() && AppliedEquippedColor.GetValue() == bUseEquippedColor)
    {
        return;
    }
    UImage* HeaderImage = Cast<UImage>(ModuleHeader->GetWidgetFromName(TEXT("SocketBarBackground")));
    if (!HeaderImage)
    {
        return;
    }

    // --- 공통 엔트리의 BP 색을 본문에도 사용한다.
    static const FName FillColor(TEXT("Fill Color"));
    static const FName DotColor(TEXT("Dot Color"));
    static const FName TextureColor(TEXT("Texture Color"));
    static const FName CRTCenterColor(TEXT("CRT Center Color"));
    static const FName CRTSweepColor(TEXT("CRT Sweep Color"));
    ModuleHeader->SetItemDisplayState(!bUseEquippedColor, bUseEquippedColor);
    UMaterialInstanceDynamic* HeaderMaterial = HeaderImage->GetDynamicMaterial();
    if (!HeaderMaterial)
    {
        return;
    }
    const FLinearColor Accent = HeaderMaterial->K2_GetVectorParameterValue(DotColor);
    const FLinearColor& Background = bUseEquippedColor
        ? EquippedCardBackground.GetValue() : SelectedCardBackground.GetValue();
    HeaderMaterial->SetVectorParameterValue(FillColor, Background);
    HeaderMaterial->SetVectorParameterValue(TextureColor, Accent);
    HeaderMaterial->SetVectorParameterValue(CRTCenterColor, Background);
    HeaderMaterial->SetVectorParameterValue(CRTSweepColor, Accent);
    if (UImage* Image = Cast<UImage>(GetWidgetFromName(TEXT("InfoBackground"))))
    {
        if (UMaterialInstanceDynamic* Material = Image->GetDynamicMaterial())
        {
            Material->SetVectorParameterValue(FillColor, Background);
            Material->SetVectorParameterValue(DotColor, Accent);
            Material->SetVectorParameterValue(TextureColor, Accent);
            Material->SetVectorParameterValue(CRTCenterColor, Background);
            Material->SetVectorParameterValue(CRTSweepColor, Accent);
        }
    }
    AppliedEquippedColor = bUseEquippedColor;
}

void UTerInventorySocketWidget::NativeOnInitialized()
{
    if (!ModuleScanInfo)
    {
        ModuleScanInfo = Cast<UTerInventoryModuleInfoWidget>(
            GetWidgetFromName(TEXT("WBP_InventoryModuleScanInfoWidget")));
    }
    if (!ModuleNameText)
    {
        ModuleNameText = Cast<UTextBlock>(GetWidgetFromName(TEXT("CommonTextBlock_32")));
    }
    if (!ModuleNameText)
    {
        ModuleNameText = Cast<UTextBlock>(GetWidgetFromName(TEXT("SocketName")));
    }
    if (!ModuleGrade)
    {
        ModuleGrade = Cast<UTextBlock>(GetWidgetFromName(TEXT("ModuleGrade")));
    }
    if (!SocketIcon)
    {
        SocketIcon = Cast<UImage>(GetWidgetFromName(GET_MEMBER_NAME_CHECKED(ThisClass, SocketIcon)));
    }
    ModuleHeader = UTerInventoryItemEntryWidget::FindModuleEntryContent(*this);
    if (ModuleHeader)
    {
        if (!ModuleNameText)
        {
            ModuleNameText = ModuleHeader->GetItemNameText();
        }
        if (!SocketIcon)
        {
            SocketIcon = ModuleHeader->GetItemIconImage();
        }
    }
    if (SocketIcon)
    {
        DefaultModuleIconBrush = SocketIcon->GetBrush();
    }
    // 데이터 수신과 정보창 표시를 분리하여 메뉴를 열 때 연출이 자동 실행되지 않게 한다.
    CompleteModuleInfoRollback();
    Super::NativeOnInitialized();
}

void UTerInventorySocketWidget::SetModuleInfo(
    const FText& Name, const FText& Description, const FText& Stats)
{
    if (ModuleName.EqualTo(Name) && ModuleDescription.EqualTo(Description) && ModuleStats.EqualTo(Stats))
    {
        return;
    }
    const bool bNameChanged = !ModuleName.EqualTo(Name);
    ModuleName = Name;
    ModuleDescription = Description;
    ModuleStats = Stats;
    if (ModuleNameText && bNameChanged)
    {
        ModuleNameText->SetText(Name);
        if (bSelected)
        {
            UTerUIEffectLibrary::RevealWidgetText(this, ModuleNameText, TextReveal);
        }
    }
    if (bSelected && ModuleScanInfo)
    {
        ModuleScanInfo->SetModuleInfo(Name, Description, Stats);
    }
}

bool UTerInventorySocketWidget::ShowModuleInfo()
{
    if (!bPresentationEnabled || !ModuleScanInfo)
    {
        return false;
    }
    if (bDismissingPresentation)
    {
        bDismissingPresentation = false;
        DismissElapsed = 0.0f;
        StopAllAnimations();
    }
    bHasPresented = true;
    SetRenderOpacity(1.0f);
    SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    SetSelected(true);
    return true;
}

void UTerInventorySocketWidget::HideModuleInfo()
{
    SetSelected(false);
    BeginPresentationDismissal();
}

void UTerInventorySocketWidget::SetSelected(bool bNewSelected)
{
    if (bSelected == bNewSelected)
    {
        return;
    }
    bSelected = bNewSelected;
    if (bSelected)
    {
        ModuleScanInfo->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        ModuleScanInfo->SetModuleInfo(ModuleName, ModuleDescription, ModuleStats);
        UTerUIEffectLibrary::RevealWidgetText(this, ModuleNameText, TextReveal);
        OnModuleInfoShown();
    }
    else
    {
        OnModuleInfoDeselected();
    }
}

void UTerInventorySocketWidget::OnModuleInfoDeselected_Implementation()
{
    BeginPresentationDismissal();
}

void UTerInventorySocketWidget::CompleteModuleInfoRollback()
{
    // 오래된 롤백 완료 알림이 다시 선택된 소켓을 숨기지 않도록 한다.
    if (!bSelected && !bDismissingPresentation && ModuleScanInfo)
    {
        ModuleScanInfo->SetVisibility(ESlateVisibility::Hidden);
    }
}

FReply UTerInventorySocketWidget::NativeOnMouseButtonDown(const FGeometry& Geometry,
    const FPointerEvent& Event)
{
    // 일반 소켓 영역은 좌클릭으로 표시한다. Button을 배치했다면 BP OnClicked에서 호출한다.
    if (Event.GetEffectingButton() == EKeys::LeftMouseButton && ShowModuleInfo())
    {
        return FReply::Handled();
    }
    return Super::NativeOnMouseButtonDown(Geometry, Event);
}

void UTerInventorySocketWidget::ApplyModulePresentation(const FTerInventoryModulePresentation& Presentation)
{
    PendingPresentation = Presentation;
    bHasPendingPresentation = true;
    if (!bPresentationEnabled)
    {
        return;
    }
    if (!Presentation.bVisible)
    {
        HideModuleInfo();
        return;
    }
    RefreshCardColors();
    ApplyModuleIcon(Presentation.Icon);
    const bool bBodyUnchanged = ModuleName.EqualTo(Presentation.Name)
        && ModuleDescription.EqualTo(Presentation.Description) && ModuleStats.EqualTo(Presentation.Stats);
    const bool bStatusChanged = ModuleScanInfo
        && ModuleScanInfo->SetModuleStatus(Presentation.EquipmentStatus, Presentation.SetBonusStatus,
            Presentation.SetEffectHeading, Presentation.SetEffects, Presentation.SetEffectLines);
    if (ModuleGrade && !ModuleGrade->GetText().EqualTo(Presentation.ModuleKind))
    {
        ModuleGrade->SetText(Presentation.ModuleKind);
    }
    const bool bReplayStatus = bSelected && bBodyUnchanged && bStatusChanged;
    SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    SetModuleInfo(Presentation.Name, Presentation.Description, Presentation.Stats);
    ShowModuleInfo();
    if (bReplayStatus)
    {
        ModuleScanInfo->ReplayReveal();
    }
}

void UTerInventorySocketWidget::SetPresentationEnabled(bool bEnabled)
{
    if (bPresentationEnabled == bEnabled)
    {
        return;
    }
    bPresentationEnabled = bEnabled;
    if (!bEnabled)
    {
        HideModuleInfo();
    }
    else if (bHasPendingPresentation)
    {
        ApplyModulePresentation(PendingPresentation);
    }
}

void UTerInventorySocketWidget::BeginPresentationDismissal()
{
    if (bDismissingPresentation)
    {
        return;
    }
    if (!bHasPresented || DismissBlinkDuration <= 0.0f)
    {
        FinishPresentationDismissal();
        return;
    }
    StopAllAnimations();
    bDismissingPresentation = true;
    DismissElapsed = 0.0f;
    SetRenderOpacity(1.0f);
    if (ModuleScanInfo)
    {
        ModuleScanInfo->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    }
    // --- 퇴장 중 이전 카드가 입력을 받지 않도록 한다.
    SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UTerInventorySocketWidget::FinishPresentationDismissal()
{
    bDismissingPresentation = false;
    bHasPresented = false;
    DismissElapsed = 0.0f;
    CompleteModuleInfoRollback();
    SetVisibility(ESlateVisibility::Hidden);
    SetRenderOpacity(1.0f);
    ResetModuleIcon();
}

// --- 목록과 공유하는 모듈 아이콘 -----------------------------
void UTerInventorySocketWidget::ApplyModuleIcon(TSoftObjectPtr<UTexture2D> Icon)
{
    if (!SocketIcon || DisplayedModuleIcon == Icon)
    {
        return;
    }
    ResetModuleIcon();
    DisplayedModuleIcon = Icon;
    if (!Icon.IsNull())
    {
        // --- UImage의 비동기 로딩은 새 요청 시 이전 요청을 취소하고 경로가 바뀐 응답을 무시한다.
        SocketIcon->SetBrushFromSoftTexture(Icon, false);
    }
}

void UTerInventorySocketWidget::ResetModuleIcon()
{
    if (SocketIcon)
    {
        // --- 빈 텍스처 설정으로 진행 중 로딩을 취소한 뒤 디자이너 브러시를 복원한다.
        SocketIcon->SetBrushFromTexture(nullptr, false);
        SocketIcon->SetBrush(DefaultModuleIconBrush);
    }
    DisplayedModuleIcon.Reset();
}

void UTerInventorySocketWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
    Super::NativeTick(Geometry, DeltaTime);
    if (!bDismissingPresentation)
    {
        return;
    }
    DismissElapsed += FMath::Max(0.0f, DeltaTime);
    if (DismissElapsed >= DismissBlinkDuration)
    {
        FinishPresentationDismissal();
        return;
    }
    const float Opacity = UTerUIEffectLibrary::GetToggleBlink(
        DismissElapsed / DismissBlinkDuration, DismissBlinkCount, true);
    if (GetRenderOpacity() != Opacity)
    {
        SetRenderOpacity(Opacity);
    }
}

void UTerInventorySocketWidget::NativeDestruct()
{
    bSelected = false;
    StopAllAnimations();
    FinishPresentationDismissal();
    Super::NativeDestruct();
}
