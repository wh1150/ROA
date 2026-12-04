#include "UI/FrontEnd/TerInventoryPlayerWidget.h"
#include "Animation/WidgetAnimation.h"
#include "Components/ListView.h"
#include "Curves/CurveFloat.h"
#include "UI/Foundation/TerUIEffectLibrary.h"

namespace TerInventoryModulePages
{
    // 외형 탭은 외형 화면에만 링크가 있다. 순환은 링크가 없는 페이즈를 건너뛴다(CycleModulePhase).
    constexpr ETerInventoryModulePhase Order[] = { ETerInventoryModulePhase::Character,
        ETerInventoryModulePhase::Weapon, ETerInventoryModulePhase::Burst, ETerInventoryModulePhase::Suget,
        ETerInventoryModulePhase::AppearanceSkeletal, ETerInventoryModulePhase::AppearanceStatic };

    int32 Find(ETerInventoryModulePhase Phase)
    {
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(Order); ++Index)
        {
            if (Order[Index] == Phase) return Index;
        }
        return INDEX_NONE;
    }
}

// --- 모듈 전환과 도킹 상태 -----------------------------

void UTerInventoryPlayerWidget::InitializeModulePhases()
{
    ClearInventorySelection();
    ClearModuleHover();
    PendingHoverSocketIndex = INDEX_NONE;
    PendingInventoryEntrySlot = FGameplayTag();
    PreparedSocketPhase = ETerInventoryModulePhase::None;
    bDockLayoutPending = false;
    ModuleDockStage = EModuleDockStage::Overview;
    DockPhase = PendingDockPhase = ETerInventoryModulePhase::None;
    DockProgress = DockElapsed = 0.0f;
    DockOpacity = 1.0f;
    bModuleSwitchCloseFinished = false;
    bSocketListOpenRequested = false;
    ResetSocketSelection();
    if (WGA_ModuleSocket_Open)
    {
        StopAnimation(WGA_ModuleSocket_Open);
    }
    ResetModulePreviewList(ModuleSocketList);
    ModuleSocketList = nullptr;
    SelectedModuleSocketIndex = INDEX_NONE;
    ModuleSocketItems.Reset();
    ModuleSocketCloseRemaining = -1.0f;
    bModulePhaseInitialized = false;
    SelectModulePhase(InitialModulePhase);
}

void UTerInventoryPlayerWidget::SelectModulePhase(ETerInventoryModulePhase Phase)
{
    if (Phase != ETerInventoryModulePhase::None && TerInventoryModulePages::Find(Phase) == INDEX_NONE)
    {
        return;
    }
    if (Phase != ETerInventoryModulePhase::None && DockPhase != ETerInventoryModulePhase::None && Phase != DockPhase)
    {
        NavigateModulePhase(Phase);
        return;
    }
    if (Phase != CurrentModulePhase)
    {
        ClearInventorySelection();
        PendingHoverSocketIndex = INDEX_NONE;
        PendingInventoryEntrySlot = FGameplayTag();
    }
    const bool bKeepPreview = ModuleDockStage == EModuleDockStage::Overview
        && Phase == HoveredModulePhase && FindModulePreviewList(Phase);
    if (!bKeepPreview)
    {
        ClearModuleHover();
    }
    HoverCloseRemaining = -1.0f;
    // 복귀 중 입력은 목적지만 교체한다. Back 연타가 복귀를 재시작하거나 메뉴를 닫지 않게 한다.
    if (ModuleDockStage == EModuleDockStage::Returning || ModuleDockStage == EModuleDockStage::ReturnClosing)
    {
        PendingDockPhase = Phase;
        return;
    }
    if (bModulePhaseInitialized && CurrentModulePhase == Phase)
    {
        return;
    }
    if (Phase == ETerInventoryModulePhase::None && DockPhase != ETerInventoryModulePhase::None)
    {
        BeginModuleReturn();
        return;
    }
    if (Phase != ETerInventoryModulePhase::None)
    {
        RequestInventoryItemsEntrance();
    }
    CurrentModulePhase = Phase;
    DockPhase = Phase;
    DockProgress = DockElapsed = 0.0f;
    DockOpacity = 1.0f;
    SelectedModuleSocketIndex = INDEX_NONE;
    ModuleSocketItems.Reset();
    ModuleDockStage = Phase == ETerInventoryModulePhase::None
        ? EModuleDockStage::Overview : EModuleDockStage::Blinking;
    bModulePhaseInitialized = true;
    OnModulePhaseChanged(Phase);
    OnModuleDockUpdated();
}

void UTerInventoryPlayerWidget::NavigateModulePhase(ETerInventoryModulePhase Phase)
{
    if (TerInventoryModulePages::Find(Phase) == INDEX_NONE)
    {
        return;
    }
    if (Phase != CurrentModulePhase)
    {
        ClearInventorySelection();
        PendingHoverSocketIndex = INDEX_NONE;
        PendingInventoryEntrySlot = FGameplayTag();
    }
    // --- 진행 중인 전환이나 복귀를 다시 시작하지 않고 목적지만 바꾼다.
    if (ModuleDockStage == EModuleDockStage::Switching || ModuleDockStage == EModuleDockStage::SwitchEntering
        || ModuleDockStage == EModuleDockStage::Returning || ModuleDockStage == EModuleDockStage::ReturnClosing)
    {
        PendingDockPhase = Phase;
        return;
    }
    if (Phase == CurrentModulePhase)
    {
        return;
    }
    RequestInventoryItemsEntrance();
    PendingDockPhase = Phase;
    ClearModuleHover();
    const bool bFromOverview = ModuleDockStage == EModuleDockStage::Overview;
    ModuleDockStage = EModuleDockStage::Switching;
    DockElapsed = 0.0f;
    DockOpacity = 1.0f;
    bModuleSwitchCloseFinished = !bSocketListOpenRequested;
    SelectedModuleSocketIndex = INDEX_NONE;
    if (bFromOverview)
    {
        // --- 하단 탭은 전신샷에서도 원위치 이동 없이 목표 위치에서 등장한다.
        DockElapsed = FMath::Max(0.0f, ModuleSwitchBlinkDuration);
        CompleteModulePhaseSwitch();
        return;
    }
    // 도킹 좌표를 유지한다. BP는 목록 Close를 실행하고 블링크 출력은 기존 프레임으로 전달한다.
    OnModuleDockUpdated();
}

void UTerInventoryPlayerWidget::CycleModulePhase(int32 Direction)
{
    if (Direction != 0)
    {
        const ETerInventoryModulePhase Phase = PendingDockPhase != ETerInventoryModulePhase::None
            && (ModuleDockStage == EModuleDockStage::Switching || ModuleDockStage == EModuleDockStage::SwitchEntering)
            ? PendingDockPhase : CurrentModulePhase;
        const int32 Index = TerInventoryModulePages::Find(Phase);
        constexpr int32 Count = UE_ARRAY_COUNT(TerInventoryModulePages::Order);
        int32 Next = Index == INDEX_NONE
            ? (Direction > 0 ? 0 : Count - 1) : (Index + (Direction > 0 ? 1 : Count - 1)) % Count;
        // --- 이 화면에 링크가 없는 페이즈는 건너뛴다(인벤토리의 외형 탭, 외형 화면의 무기·버스트·스겟).
        for (int32 Step = 0; Step < Count && GetModuleLinks(TerInventoryModulePages::Order[Next]).IsEmpty(); ++Step)
        {
            Next = (Next + (Direction > 0 ? 1 : Count - 1)) % Count;
        }
        NavigateModulePhase(TerInventoryModulePages::Order[Next]);
    }
}

void UTerInventoryPlayerWidget::BeginModuleReturn()
{
    RequestInventoryItemsEntrance();
    const bool bWaitForClose = ShouldShowModuleSockets() || ModuleDockStage == EModuleDockStage::Switching;
    PendingDockPhase = ETerInventoryModulePhase::None;
    DockReturnStart = DockProgress;
    DockElapsed = 0.0f;
    DockOpacity = 1.0f;
    SelectedModuleSocketIndex = INDEX_NONE;
    ModuleDockStage = bWaitForClose ? EModuleDockStage::ReturnClosing : EModuleDockStage::Returning;
    // Close가 끝날 때까지 도킹 좌표를 유지하고 BP 완료 알림에서 복귀를 이어간다.
    OnModuleDockUpdated();
    if (!bWaitForClose)
    {
        UpdateModuleDock(0.0f);
    }
}

void UTerInventoryPlayerWidget::CompleteModulePhaseSwitch()
{
    if (ModuleDockStage == EModuleDockStage::ReturnClosing)
    {
        ModuleDockStage = EModuleDockStage::Returning;
        DockElapsed = 0.0f;
        OnModuleDockUpdated();
        UpdateModuleDock(0.0f);
        return;
    }
    if (ModuleDockStage != EModuleDockStage::Switching)
    {
        return;
    }
    if (!bModuleSwitchCloseFinished)
    {
        bModuleSwitchCloseFinished = true;
        DockElapsed = 0.0f;
    }
    if (DockElapsed < FMath::Max(0.0f, ModuleSwitchBlinkDuration))
    {
        return;
    }
    CurrentModulePhase = DockPhase = PendingDockPhase;
    PendingDockPhase = ETerInventoryModulePhase::None;
    // --- 하단 페이지 전환은 도킹 위치에서 새 해칭 아이콘을 블링크한다.
    ModuleDockStage = EModuleDockStage::SwitchEntering;
    DockProgress = 1.0f;
    DockElapsed = 0.0f;
    DockOpacity = 0.0f;
    OnModulePhaseChanged(CurrentModulePhase);
    OnModuleDockUpdated();
}

FTerInventoryModuleDockFrame UTerInventoryPlayerWidget::GetModuleLinkDockFrame(
    ETerInventoryModulePhase Phase) const
{
    FTerInventoryModuleDockFrame Frame;
    if (DockPhase == ETerInventoryModulePhase::None)
    {
        return Frame;
    }
    Frame.Visibility = Phase == DockPhase ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Hidden;
    Frame.bDecorationsVisible = false;
    if (Phase == DockPhase)
    {
        Frame.Progress = DockProgress;
        Frame.Opacity = DockOpacity;
    }
    return Frame;
}

bool UTerInventoryPlayerWidget::ShouldShowModuleSockets() const
{
    // --- 목록이 없거나 엔트리 수가 0인 그룹은 해칭 아이콘만 표시한다.
    return ModuleDockStage == EModuleDockStage::Focused && FindModulePreviewList(CurrentModulePhase);
}

void UTerInventoryPlayerWidget::UpdateModuleDock(float DeltaTime)
{
    if (ModuleDockStage == EModuleDockStage::Overview || ModuleDockStage == EModuleDockStage::Focused
        || ModuleDockStage == EModuleDockStage::ReturnClosing)
    {
        return;
    }
    if (DeltaTime <= 0.0f && !(ModuleDockStage == EModuleDockStage::Returning && DockReturnStart <= 0.0f))
    {
        return;
    }
    if (bDockLayoutPending)
    {
        // --- 숨긴 목록의 배치가 Slate에 반영된 뒤 최종 목표로 이동한다.
        bDockLayoutPending = false;
        return;
    }
    DockElapsed += FMath::Max(0.0f, DeltaTime);
    if (ModuleDockStage == EModuleDockStage::Switching || ModuleDockStage == EModuleDockStage::SwitchEntering)
    {
        UpdateModuleSwitch();
        return;
    }
    if (ModuleDockStage == EModuleDockStage::Blinking)
    {
        if (DockBlinkDuration > 0.0f && DockElapsed < DockBlinkDuration)
        {
            SetDockOpacity(EvaluateBlinkOpacity(DockElapsed / DockBlinkDuration, DockBlinkCount, false));
            return;
        }
        DockElapsed = FMath::Max(0.0f, DockElapsed - DockBlinkDuration);
        DockOpacity = 1.0f;
        ModuleDockStage = EModuleDockStage::Moving;
    }
    UpdateModuleDockMovement();
}

void UTerInventoryPlayerWidget::UpdateModuleSwitch()
{
    if (ModuleDockStage == EModuleDockStage::Switching && !bModuleSwitchCloseFinished)
    {
        // --- 시간차 목록 퇴장이 끝난 뒤 아이콘 퇴장 시간을 시작한다.
        DockElapsed = 0.0f;
        return;
    }
    const bool bEntering = ModuleDockStage == EModuleDockStage::SwitchEntering;
    const bool bFinished = ModuleSwitchBlinkDuration <= 0.0f || DockElapsed >= ModuleSwitchBlinkDuration;
    const float Progress = bFinished ? 1.0f : DockElapsed / ModuleSwitchBlinkDuration;
    SetDockOpacity(bFinished ? (bEntering ? 1.0f : 0.0f)
        : EvaluateBlinkOpacity(Progress, ModuleSwitchBlinkCount, bEntering));
    if (!bFinished)
    {
        return;
    }
    if (bEntering)
    {
        ModuleDockStage = EModuleDockStage::Focused;
        OnModuleDockUpdated();
        const ETerInventoryModulePhase NextPhase = PendingDockPhase;
        PendingDockPhase = ETerInventoryModulePhase::None;
        if (NextPhase != ETerInventoryModulePhase::None)
        {
            NavigateModulePhase(NextPhase);
        }
    }
    else
    {
        CompleteModulePhaseSwitch();
    }
}

void UTerInventoryPlayerWidget::SetDockOpacity(float Opacity)
{
    if (DockOpacity != Opacity)
    {
        DockOpacity = Opacity;
        OnModuleDockUpdated();
    }
}

float UTerInventoryPlayerWidget::EvaluateBlinkOpacity(float Progress, int32 Count, bool bEntering)
{
    return UTerUIEffectLibrary::GetToggleBlink(Progress, Count, !bEntering);
}

void UTerInventoryPlayerWidget::UpdateModuleDockMovement()
{
    const bool bReturning = ModuleDockStage == EModuleDockStage::Returning;
    const float Duration = bReturning ? DockReturnDuration : DockMoveDuration;
    const float Time = Duration > 0.0f ? FMath::Min(DockElapsed / Duration, 1.0f) : 1.0f;
    const float Alpha = DockMoveCurve && Time > 0.0f && Time < 1.0f
        ? FMath::Clamp(DockMoveCurve->GetFloatValue(Time), 0.0f, 1.0f) : Time;
    DockProgress = bReturning ? DockReturnStart * (1.0f - Alpha) : Alpha;
    if (Time >= 1.0f || (bReturning && DockReturnStart <= 0.0f))
    {
        if (bReturning && PendingDockPhase != ETerInventoryModulePhase::None)
        {
            // --- 복귀 중 새 모듈을 고르면 전신샷 상태를 알리지 않고 그 모듈로 진입한다.
            ModuleDockStage = EModuleDockStage::Switching;
            bModuleSwitchCloseFinished = true;
            DockElapsed = FMath::Max(0.0f, ModuleSwitchBlinkDuration);
            CompleteModulePhaseSwitch();
            return;
        }
        ModuleDockStage = bReturning ? EModuleDockStage::Overview : EModuleDockStage::Focused;
        if (bReturning)
        {
            DockPhase = CurrentModulePhase = ETerInventoryModulePhase::None;
            OnModulePhaseChanged(CurrentModulePhase);
        }
    }
    OnModuleDockUpdated();
    if (bReturning && ModuleDockStage == EModuleDockStage::Overview)
    {
        // 선택 아이콘의 복귀 이동이 끝난 뒤 모든 링크를 함께 블링크한다.
        ReplayModuleLinks(true);
    }
}
