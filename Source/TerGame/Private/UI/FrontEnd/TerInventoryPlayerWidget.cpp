#include "UI/FrontEnd/TerInventoryPlayerWidget.h"

#include "Components/TextBlock.h"
#include "UI/Foundation/TerUIEffectLibrary.h"

#include "Camera/CameraComponent.h"
#include "Animation/WidgetAnimation.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Components/ListView.h"
#include "Components/MeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Curves/CurveFloat.h"
#include "GameFramework/Character.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UI/FrontEnd/TerInventoryScreen.h"
#include "UI/FrontEnd/TerInventorySocketData.h"
#include "UI/Foundation/TerHUDAnimationLibrary.h"
#include "UI/Foundation/TerUIEffectLibrary.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/UObjectIterator.h"
#include "UI/Viewmodel/TerEquipmentViewModel.h"
#include "UI/Viewmodel/TerEquipmentSlotViewModel.h"

UTerInventoryPlayerWidget::UTerInventoryPlayerWidget(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(
        TEXT("/Game/Ter/UI/Style/Materials/M_Inventory_BodyLeaders.M_Inventory_BodyLeaders"));
    BodyLeaderMaterial = Material.Object;
    for (int32 Index = 0; Index < MaxBodyLeaders; ++Index)
    {
        LeaderParameterNames[Index] = FName(*FString::Printf(TEXT("Leader%d"), Index));
        ElbowParameterNames[Index] = FName(*FString::Printf(TEXT("Elbow%d"), Index));
    }
}

void UTerInventoryPlayerWidget::InitializeModulePhases()
{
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
    if (SocketListOverlay)
    {
        SocketListOverlay->SetVisibility(ESlateVisibility::Collapsed);
    }
    SelectedModuleSocketIndex = INDEX_NONE;
    ModuleSocketItems.Reset();
    ModuleSocketCloseRemaining = -1.0f;
    bModulePhaseInitialized = false;
    SelectModulePhase(InitialModulePhase);
}

void UTerInventoryPlayerWidget::SelectModulePhase(ETerInventoryModulePhase Phase)
{
    if (static_cast<uint8>(Phase) > static_cast<uint8>(ETerInventoryModulePhase::None))
    {
        return;
    }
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
    if (DockPhase != ETerInventoryModulePhase::None && Phase != DockPhase)
    {
        BeginModuleReturn(Phase);
        return;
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

void UTerInventoryPlayerWidget::BeginModuleReturn(ETerInventoryModulePhase NextPhase)
{
    const bool bWaitForClose = ShouldShowModuleSockets() || ModuleDockStage == EModuleDockStage::Switching;
    PendingDockPhase = NextPhase;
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
    }
    else if (bModuleSwitchCloseFinished)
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
    if (ModuleDockStage == EModuleDockStage::Overview && PendingDockPhase != ETerInventoryModulePhase::None)
    {
        const ETerInventoryModulePhase Next = PendingDockPhase;
        PendingDockPhase = ETerInventoryModulePhase::None;
        SelectModulePhase(Next);
    }
}

void UTerInventoryPlayerWidget::NavigateModulePhase(ETerInventoryModulePhase Phase)
{
    if (static_cast<uint8>(Phase) >= static_cast<uint8>(ETerInventoryModulePhase::None))
    {
        return;
    }
    if (ModuleDockStage == EModuleDockStage::Switching)
    {
        PendingDockPhase = Phase;
        return;
    }
    if (ModuleDockStage != EModuleDockStage::Focused && ModuleDockStage != EModuleDockStage::SwitchEntering)
    {
        SelectModulePhase(Phase);
        return;
    }
    if (Phase == CurrentModulePhase)
    {
        return;
    }
    PendingDockPhase = Phase;
    ModuleDockStage = EModuleDockStage::Switching;
    DockElapsed = 0.0f;
    DockOpacity = 1.0f;
    bModuleSwitchCloseFinished = false;
    SelectedModuleSocketIndex = INDEX_NONE;
    // 도킹 좌표를 유지한다. BP는 목록 Close를 실행하고 블링크 출력은 기존 프레임으로 전달한다.
    OnModuleDockUpdated();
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
    bModuleSwitchCloseFinished = true;
    if (DockElapsed < FMath::Max(0.0f, ModuleSwitchBlinkDuration))
    {
        return;
    }
    CurrentModulePhase = DockPhase = PendingDockPhase;
    PendingDockPhase = ETerInventoryModulePhase::None;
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
    Frame.Visibility = Phase == DockPhase ? ESlateVisibility::Visible : ESlateVisibility::Hidden;
    Frame.bDecorationsVisible = false;
    if (Phase == DockPhase)
    {
        Frame.Progress = DockProgress;
        Frame.Opacity = DockOpacity;
        Frame.ScaleMultiplier = FMath::Lerp(1.0f, DockedIconScale, DockProgress);
    }
    return Frame;
}

bool UTerInventoryPlayerWidget::ShouldShowModuleSockets() const
{
    return ModuleDockStage == EModuleDockStage::Focused || ModuleDockStage == EModuleDockStage::SwitchEntering;
}

TArray<UObject*> UTerInventoryPlayerWidget::GetModuleSocketItems()
{
    ModuleSocketItems.Reset();
    if (CurrentModulePhase == ETerInventoryModulePhase::Character)
    {
        TArray<UObject*> Result;
        if (!EquipmentViewModel)
        {
            return Result;
        }
        const FGameplayTag PartTypes[] = { TerEquipmentSlotTags::CharacterModule_Head,
            TerEquipmentSlotTags::CharacterModule_Torso, TerEquipmentSlotTags::CharacterModule_Arm,
            TerEquipmentSlotTags::CharacterModule_Leg };
        Result.Reserve(UE_ARRAY_COUNT(PartTypes));
        ModuleSocketItems.Reserve(UE_ARRAY_COUNT(PartTypes));
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(PartTypes); ++Index)
        {
            const FTerEquipmentSlot EquipmentSlot(PartTypes[Index]);
            const UTerEquipmentSlotViewModel* View = EquipmentViewModel->FindSlot(EquipmentSlot);
            if (!View)
            {
                continue;
            }
            UTerInventoryModuleSocketItem* Item = NewObject<UTerInventoryModuleSocketItem>(this);
            if (CharacterModuleSockets.IsValidIndex(Index))
            {
                Item->Definition = CharacterModuleSockets[Index];
            }
            Item->Definition.Label = View->DisplayName;
            Item->EquipmentSlot = View->Slot;
            Item->SocketIndex = Result.Num();
            ModuleSocketItems.Add(Item);
            Result.Add(Item);
        }
        return Result;
    }
    const TArray<FTerInventoryModuleSocketDefinition>* Definitions = nullptr;
    switch (CurrentModulePhase)
    {
    case ETerInventoryModulePhase::Weapon:
        Definitions = &WeaponModuleSockets;
        break;
    case ETerInventoryModulePhase::Suget:
        Definitions = &SugetModuleSockets;
        break;
    default:
        break;
    }
    TArray<UObject*> Result;
    if (!Definitions)
    {
        return Result;
    }
    Result.Reserve(Definitions->Num());
    ModuleSocketItems.Reserve(Definitions->Num());
    for (const FTerInventoryModuleSocketDefinition& Definition : *Definitions)
    {
        UTerInventoryModuleSocketItem* Item = NewObject<UTerInventoryModuleSocketItem>(this);
        Item->Definition = Definition;
        Item->SocketIndex = Result.Num();
        const int32 AdditionalSlotCount = FMath::Max(0, Definition.AdditionalModuleSlots);
        Item->AdditionalSlots.Reserve(AdditionalSlotCount);
        for (int32 Index = 0; Index < AdditionalSlotCount; ++Index)
        {
            Item->AdditionalSlots.Add(NewObject<UTerInventoryAdditionalModuleSlotItem>(Item));
        }
        ModuleSocketItems.Add(Item);
        Result.Add(Item);
    }
    return Result;
}

void UTerInventoryPlayerWidget::SelectModuleSocket(UObject* Item)
{
    const UTerInventoryModuleSocketItem* Socket = Cast<UTerInventoryModuleSocketItem>(Item);
    if (!Socket || !ModuleSocketItems.Contains(Socket) || !ShouldShowModuleSockets())
    {
        return;
    }
    if (Socket->SocketIndex != SelectedModuleSocketIndex)
    {
        if (CurrentModulePhase == ETerInventoryModulePhase::Character
            && (!EquipmentViewModel || !EquipmentViewModel->SelectSlot(Socket->EquipmentSlot)))
        {
            return;
        }
        SelectedModuleSocketIndex = Socket->SocketIndex;
        OnModuleSocketSelected(SelectedModuleSocketIndex);
    }
    if (CurrentModulePhase == ETerInventoryModulePhase::Character && CommonListView_88)
    {
        // 같은 부위를 다시 눌러도 선택 연출은 재시작하지 않고 아이템 선택 단계에 재진입한다.
        bSelectingInventoryItem = true;
        bSocketFocusPending = false;
        CommonListView_88->SetUserFocus(GetOwningPlayer());
        if (CommonListView_88->GetNumItems() > 0)
        {
            CommonListView_88->NavigateToIndex(0);
        }
    }
}

void UTerInventoryPlayerWidget::PlayModuleSocketClose(UListView* SocketList)
{
    bSelectingInventoryItem = false;
    bSocketFocusPending = false;
    if (EquipmentViewModel && EquipmentViewModel->bHasSelectedSlot)
    {
        EquipmentViewModel->ClearSelection();
    }
    float EndTime = 0.0f;
    if (bSelectionIndicatorPresented && WGA_SelectionBar_Disappear)
    {
        if (WGA_SelectionBar_Appear)
        {
            StopAnimation(WGA_SelectionBar_Appear);
        }
        PlayAnimation(WGA_SelectionBar_Disappear);
        EndTime = WGA_SelectionBar_Disappear->GetEndTime()
            - WGA_SelectionBar_Disappear->GetStartTime();
    }
    if (SocketList)
    {
        for (UUserWidget* Entry : SocketList->GetDisplayedEntryWidgets())
        {
            if (UTerInventoryModuleSocketEntryWidget* SocketEntry =
                Cast<UTerInventoryModuleSocketEntryWidget>(Entry))
            {
                SocketEntry->PlaySocketClose();
                EndTime = FMath::Max(EndTime, SocketEntry->GetSocketCloseEndTime());
            }
        }
    }
    ModuleSocketCloseRemaining = EndTime;
}

void UTerInventoryPlayerWidget::UpdateModuleSocketClose(float DeltaTime)
{
    if (ModuleSocketCloseRemaining < 0.0f)
    {
        return;
    }
    ModuleSocketCloseRemaining -= DeltaTime;
    if (ModuleSocketCloseRemaining < 0.0f)
    {
        // BP 콜백이 새 Close를 요청할 수 있으므로 완료 상태를 먼저 확정한다.
        ModuleSocketCloseRemaining = -1.0f;
        OnModuleSocketCloseFinished();
    }
}

void UTerInventoryPlayerWidget::CycleModulePhase(int32 Direction)
{
    if (Direction != 0)
    {
        const ETerInventoryModulePhase Phase = ModuleDockStage == EModuleDockStage::Switching
            ? PendingDockPhase : CurrentModulePhase;
        const int32 Index = static_cast<int32>(Phase);
        const int32 Next = CurrentModulePhase == ETerInventoryModulePhase::None
            ? (Direction > 0 ? 0 : 2) : (Index + (Direction > 0 ? 1 : 2)) % 3;
        NavigateModulePhase(static_cast<ETerInventoryModulePhase>(Next));
    }
}

void UTerInventoryPlayerWidget::NativeConstruct()
{
    Super::NativeConstruct();
    MenuOwner = GetTypedOuter<UTerInventoryScreen>();
    UnbindModuleInputs();
    BindModuleInputs();
    if (MenuOwner.IsValid())
    {
        MenuOwner->OnActivated().AddUObject(this, &ThisClass::HandleMenuActivated);
        MenuOwner->OnDeactivated().AddUObject(this, &ThisClass::EndBodyLeaders);
    }
    OnNativeVisibilityChanged.AddUObject(this, &ThisClass::HandleVisibilityChanged);
    HandleMenuActivated();
}

void UTerInventoryPlayerWidget::NativeDestruct()
{
    bNavigationFocusPending = false;
    UnbindModuleInputs();
    ModuleSocketCloseRemaining = -1.0f;
    ResetSocketSelection();
    SetEquipmentViewModel(nullptr);
    if (MenuOwner.IsValid())
    {
        MenuOwner->OnActivated().RemoveAll(this);
        MenuOwner->OnDeactivated().RemoveAll(this);
    }
    OnNativeVisibilityChanged.RemoveAll(this);
    MenuOwner.Reset();
    EndBodyLeaders();
    ClearCollectionLeaders();
    Super::NativeDestruct();
}

void UTerInventoryPlayerWidget::HandleMenuActivated()
{
    if (IsDesignTime() || !IsVisible() || (MenuOwner.IsValid() && !MenuOwner->IsActivated()))
    {
        return;
    }
    BeginBodyLeaders();
}

void UTerInventoryPlayerWidget::RegisterCollectionLeader(
    UTerInventorySocketCollectionItem* Collection, UWidget* ConnectionWidget)
{
    if (!IsValid(ConnectionWidget))
    {
        return;
    }
    if (!IsValid(Collection))
    {
        CollectionLeaders.RemoveAll([ConnectionWidget](const FTerInventoryCollectionLeader& Leader)
        {
            return Leader.ConnectionWidget.Get() == ConnectionWidget;
        });
        return;
    }
    for (FTerInventoryCollectionLeader& Leader : CollectionLeaders)
    {
        if (Leader.ConnectionWidget.Get() == ConnectionWidget)
        {
            Leader.Collection = Collection;
            return;
        }
    }
    FTerInventoryCollectionLeader& Leader = CollectionLeaders.AddDefaulted_GetRef();
    Leader.Collection = Collection;
    Leader.ConnectionWidget = ConnectionWidget;
}

void UTerInventoryPlayerWidget::ClearCollectionLeaders()
{
    CollectionLeaders.Reset();
    if (BodyLeaderMID)
    {
        BodyLeaderMID->SetScalarParameterValue(TEXT("LeaderCount"), 0);
    }
}

void UTerInventoryPlayerWidget::HandleVisibilityChanged(ESlateVisibility NewVisibility)
{
    if (NewVisibility == ESlateVisibility::Collapsed || NewVisibility == ESlateVisibility::Hidden)
    {
        EndBodyLeaders();
    }
    else
    {
        HandleMenuActivated();
    }
}

void UTerInventoryPlayerWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
    Super::NativeTick(Geometry, DeltaTime);
    UpdateModuleDock(UTerHUDAnimationLibrary::GetHUDDeltaSeconds(this));
    UpdateModuleSocketClose(DeltaTime);
    UpdateSelectionIndicator(UTerHUDAnimationLibrary::GetHUDDeltaSeconds(this));
    UpdatePendingSocketFocus();
    const APlayerController* Player = GetOwningPlayer();
    if (!bShowBodyLeaders || !IsVisible() || !Player
        || (MenuOwner.IsValid() && !MenuOwner->IsActivated()))
    {
        EndBodyLeaders();
        return;
    }
    if (BodyLeaderPawn.Get() != Player->GetPawn())
    {
        EndBodyLeaders();
    }
    if (!BodyLeaderMID)
    {
        BeginBodyLeaders();
    }
    UpdateBodyLeaders();
}

void UTerInventoryPlayerWidget::BeginBodyLeaders()
{
    EndBodyLeaders();
    APlayerController* Player = GetOwningPlayer();
    APawn* Pawn = Player ? Player->GetPawn() : nullptr;
    if (!bShowBodyLeaders || !Pawn || !BodyLeaderMaterial)
    {
        return;
    }
    TInlineComponentArray<UCameraComponent*> Cameras(Player->GetViewTarget());
    for (UCameraComponent* Camera : Cameras)
    {
        if (Camera->IsActive())
        {
            BodyLeaderCamera = Camera;
            break;
        }
    }
    if (!BodyLeaderCamera.IsValid())
    {
        return;
    }

    // 스캔 등 다른 효과가 사용하는 스텐실 번호를 피하고 원래 메시 설정은 보관한다.
    TSet<int32> UsedStencils;
    for (TObjectIterator<UMeshComponent> It; It; ++It)
    {
        if (It->GetWorld() == GetWorld() && It->bRenderCustomDepth)
        {
            UsedStencils.Add(It->CustomDepthStencilValue);
        }
    }
    for (int32 Stencil = 1; Stencil < 255; ++Stencil)
    {
        if (!UsedStencils.Contains(Stencil))
        {
            BodyStencil = Stencil;
            break;
        }
    }
    if (BodyStencil == 0)
    {
        return;
    }
    TInlineComponentArray<USkeletalMeshComponent*> Meshes(Pawn);
    for (USkeletalMeshComponent* Mesh : Meshes)
    {
        if (!Mesh->IsVisible() || Mesh->bHiddenInGame || !Mesh->bRenderInMainPass
            || !Mesh->GetSkeletalMeshAsset())
        {
            continue;
        }
        FTerInventoryOutlineMeshState& State = OutlineMeshes.AddDefaulted_GetRef();
        State.Mesh = Mesh;
        State.bPreviousCustomDepth = Mesh->bRenderCustomDepth;
        State.PreviousStencil = Mesh->CustomDepthStencilValue;
        Mesh->SetRenderCustomDepth(true);
        Mesh->SetCustomDepthStencilValue(BodyStencil);
    }
    if (OutlineMeshes.IsEmpty())
    {
        EndBodyLeaders();
        return;
    }
    BodyLeaderPawn = Pawn;
    BodyLeaderMID = UMaterialInstanceDynamic::Create(BodyLeaderMaterial, this);
    BodyLeaderMID->SetScalarParameterValue(TEXT("BodyStencil"), BodyStencil);
    PreviousPostProcessWeight = BodyLeaderCamera->PostProcessBlendWeight;
    BodyLeaderCamera->AddOrUpdateBlendable(BodyLeaderMID, 1.0f);
    BodyLeaderCamera->SetPostProcessBlendWeight(1.0f);
    UpdateBodyLeaders();
}

void UTerInventoryPlayerWidget::EndBodyLeaders()
{
    if (BodyLeaderCamera.IsValid() && BodyLeaderMID)
    {
        BodyLeaderCamera->RemoveBlendable(BodyLeaderMID);
        BodyLeaderCamera->SetPostProcessBlendWeight(PreviousPostProcessWeight);
    }
    for (const FTerInventoryOutlineMeshState& State : OutlineMeshes)
    {
        if (USkeletalMeshComponent* Mesh = State.Mesh.Get())
        {
            Mesh->SetRenderCustomDepth(State.bPreviousCustomDepth);
            Mesh->SetCustomDepthStencilValue(State.PreviousStencil);
        }
    }
    OutlineMeshes.Reset();
    BodyLeaderMID = nullptr;
    BodyLeaderCamera.Reset();
    BodyLeaderPawn.Reset();
    BodyStencil = 0;
}

USkeletalMeshComponent* UTerInventoryPlayerWidget::ResolveSocketMesh(
    const UTerInventorySocketCollectionItem& Collection,
    TConstArrayView<USkeletalMeshComponent*> Meshes) const
{
    APawn* Pawn = BodyLeaderPawn.Get();
    if (!Pawn)
    {
        return nullptr;
    }
    if (Collection.LeaderMeshComponentName.IsNone())
    {
        const ACharacter* Character = Cast<ACharacter>(Pawn);
        USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : nullptr;
        if (Mesh && Mesh->DoesSocketExist(Collection.LeaderSocketName))
        {
            return Mesh;
        }
    }
    for (USkeletalMeshComponent* Mesh : Meshes)
    {
        if (!Collection.LeaderMeshComponentName.IsNone())
        {
            if (Mesh->GetFName() == Collection.LeaderMeshComponentName)
            {
                return Mesh;
            }
        }
        else if (Mesh->IsVisible() && Mesh->DoesSocketExist(Collection.LeaderSocketName))
        {
            return Mesh;
        }
    }
    return nullptr;
}

void UTerInventoryPlayerWidget::UpdateBodyLeaders()
{
    APlayerController* Player = GetOwningPlayer();
    if (!BodyLeaderMID || !Player)
    {
        return;
    }
    int32 Width = 0;
    int32 Height = 0;
    Player->GetViewportSize(Width, Height);
    if (Width <= 0 || Height <= 0)
    {
        return;
    }
    const FVector2D ViewSize(Width, Height);
    TInlineComponentArray<USkeletalMeshComponent*> Meshes(BodyLeaderPawn.Get());
    const FGeometry ScreenGeometry = UWidgetLayoutLibrary::GetPlayerScreenWidgetGeometry(Player);
    const FVector2D ScreenSize = ScreenGeometry.GetLocalSize();
    BodyLeaderMID->SetVectorParameterValue(TEXT("OutlineColor"), OutlineColor);
    BodyLeaderMID->SetScalarParameterValue(TEXT("OutlineThickness"), OutlineThickness);
    FLinearColor VisibleLeaderColor = LeaderColor;
    VisibleLeaderColor.A *= FMath::Clamp(CollectionLeaderOpacity, 0.0f, 1.0f);
    BodyLeaderMID->SetVectorParameterValue(TEXT("LeaderColor"), VisibleLeaderColor);
    BodyLeaderMID->SetScalarParameterValue(TEXT("LeaderThickness"), LeaderThickness);
    int32 Count = 0;
    CollectionLeaders.RemoveAll([](const FTerInventoryCollectionLeader& Leader)
    {
        return !Leader.Collection.IsValid() || !Leader.ConnectionWidget.IsValid();
    });
    for (const FTerInventoryCollectionLeader& Leader : CollectionLeaders)
    {
        if (Count >= MaxBodyLeaders || ScreenSize.IsNearlyZero() || CollectionLeaderOpacity <= 0.0f)
        {
            break;
        }
        const UTerInventorySocketCollectionItem* Collection = Leader.Collection.Get();
        const UWidget* Widget = Leader.ConnectionWidget.Get();
        const FGeometry WidgetGeometry = Widget->GetCachedGeometry();
        if (!Widget->IsVisible() || WidgetGeometry.GetLocalSize().IsNearlyZero())
        {
            continue;
        }
        USkeletalMeshComponent* Mesh = ResolveSocketMesh(*Collection, Meshes);
        FVector2D Start;
        if (!Mesh || !Mesh->DoesSocketExist(Collection->LeaderSocketName)
            || !Player->ProjectWorldLocationToScreen(
                Mesh->GetSocketLocation(Collection->LeaderSocketName), Start, true))
        {
            continue;
        }
        // Slate 절대 좌표를 플레이어 화면으로 한 번 변환한다. DPI와 창 원점은 Geometry가 처리한다.
        const FVector2D EndUV = ScreenGeometry.AbsoluteToLocal(
            WidgetGeometry.LocalToAbsolute(FVector2D::ZeroVector)) / ScreenSize;
        const FVector2D End = EndUV * ViewSize;
        const FVector2D EdgeUV = ScreenGeometry.AbsoluteToLocal(
            WidgetGeometry.LocalToAbsolute(
                FVector2D(WidgetGeometry.GetLocalSize().X, 0.0))) / ScreenSize;
        const double Run = FMath::Min(FMath::Abs((EdgeUV.X - EndUV.X) * Width),
            FMath::Abs(End.X - Start.X));
        const FVector2D Elbow(End.X + (Start.X >= End.X ? Run : -Run), End.Y);
        // GPU에서 몸체 내부를 가리므로 CPU에는 소켓부터 시작하는 가상 선만 전달한다.
        BodyLeaderMID->SetVectorParameterValue(LeaderParameterNames[Count],
            FLinearColor(Start.X / Width, Start.Y / Height, End.X / Width, End.Y / Height));
        BodyLeaderMID->SetVectorParameterValue(ElbowParameterNames[Count],
            FLinearColor(Elbow.X / Width, Elbow.Y / Height, 0.0f, 0.0f));
        ++Count;
    }
    BodyLeaderMID->SetScalarParameterValue(TEXT("LeaderCount"), Count);
}


void UTerInventoryPlayerWidget::ReplayInventoryText()
{
    for (FName Name : RevealTextNames)
    {
        UTerUIEffectLibrary::RevealWidgetText(this, Cast<UTextBlock>(GetWidgetFromName(Name)), TextReveal);
    }
}
