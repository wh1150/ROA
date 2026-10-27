#include "UI/FrontEnd/TerInventorySocketWidget.h"

#include "Components/TextBlock.h"
#include "UI/Foundation/TerUIEffectLibrary.h"
#include "InputCoreTypes.h"
#include "UI/FrontEnd/TerInventoryModuleInfoWidget.h"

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
    // 데이터 수신과 정보창 표시를 분리하여 메뉴를 열 때 연출이 자동 실행되지 않게 한다.
    CompleteModuleInfoRollback();
    if (WGA_Selected)
    {
        FWidgetAnimationDynamicEvent Finished;
        Finished.BindDynamic(this, &ThisClass::HandleSelectionAnimationFinished);
        BindToAnimationFinished(WGA_Selected, Finished);
    }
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
    if (!ModuleScanInfo)
    {
        return false;
    }
    SetSelected(true);
    return true;
}

void UTerInventorySocketWidget::HideModuleInfo()
{
    SetSelected(false);
}

void UTerInventorySocketWidget::SetSelected(bool bNewSelected)
{
    if (bSelected == bNewSelected)
    {
        return;
    }
    bSelected = bNewSelected;
    bDefaultRollbackPlaying = false;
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
    if (WGA_Selected)
    {
        bDefaultRollbackPlaying = true;
        PlayAnimationReverse(WGA_Selected);
    }
    else
    {
        CompleteModuleInfoRollback();
    }
}

void UTerInventorySocketWidget::CompleteModuleInfoRollback()
{
    // 오래된 롤백 완료 알림이 다시 선택된 소켓을 숨기지 않도록 한다.
    if (!bSelected && ModuleScanInfo)
    {
        bDefaultRollbackPlaying = false;
        ModuleScanInfo->SetVisibility(ESlateVisibility::Hidden);
    }
}

void UTerInventorySocketWidget::HandleSelectionAnimationFinished()
{
    if (bDefaultRollbackPlaying && !IsAnimationPlaying(WGA_Selected))
    {
        CompleteModuleInfoRollback();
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
    if (!Presentation.bVisible)
    {
        HideModuleInfo();
        SetVisibility(ESlateVisibility::Hidden);
        return;
    }
    const bool bBodyUnchanged = ModuleName.EqualTo(Presentation.Name)
        && ModuleDescription.EqualTo(Presentation.Description) && ModuleStats.EqualTo(Presentation.Stats);
    const bool bStatusChanged = ModuleScanInfo
        && ModuleScanInfo->SetModuleStatus(Presentation.EquipmentStatus, Presentation.SetBonusStatus);
    const bool bReplayStatus = bSelected && bBodyUnchanged && bStatusChanged;
    SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    SetModuleInfo(Presentation.Name, Presentation.Description, Presentation.Stats);
    ShowModuleInfo();
    if (bReplayStatus)
    {
        ModuleScanInfo->ReplayReveal();
    }
}
