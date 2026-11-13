#include "UI/FrontEnd/TerInventoryPlayerWidget.h"
#include "Animation/WidgetAnimation.h"
#include "Camera/TerCameraTags.h"
#include "Channels/MovieSceneChannelProxy.h"
#include "Channels/MovieSceneFloatChannel.h"
#include "Components/TextBlock.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "MovieScene.h"
#include "MovieSceneSection.h"
#include "MovieSceneTrack.h"
#include "UI/FrontEnd/TerInventoryScreen.h"
#include "UI/FrontEnd/TerInventorySocketWidget.h"
#include "UI/FrontEnd/TerKeyHintWidget.h"
#include "UI/Foundation/TerUIEffectLibrary.h"

// --- 위젯 수명과 화면 갱신 -----------------------------

float UTerInventoryPlayerWidget::GetInventorySelectionBlinkOpacity() const
{
    const UWidgetAnimation* Animation = bInventorySelectionBarDisappearing ? WGA_SelectionBar_Disappear.Get()
        : (bInventorySelectionBarAppearing ? WGA_SelectionBar_Appear.Get() : nullptr);
    const UMovieScene* Scene = Animation ? Animation->GetMovieScene() : nullptr;
    if (!Scene || !SocketSelectionIndicator)
    {
        return 1.0f;
    }

    static const FName OpacityTrack(TEXT("RenderOpacity"));
    const FFrameTime Time = Scene->GetTickResolution().AsFrameTime(
        Animation->GetStartTime() + InventorySelectionBarBlinkElapsed);
    for (const FWidgetAnimationBinding& Binding : Animation->GetBindings())
    {
        if (Binding.WidgetName != SocketSelectionIndicator->GetFName())
        {
            continue;
        }
        if (const FMovieSceneBinding* SceneBinding = Scene->FindBinding(Binding.AnimationGuid))
        {
            for (const UMovieSceneTrack* Track : SceneBinding->GetTracks())
            {
                if (!Track || Track->GetTrackName() != OpacityTrack)
                {
                    continue;
                }
                for (const UMovieSceneSection* Section : Track->GetAllSections())
                {
                    const FMovieSceneFloatChannel* Channel = Section
                        ? Section->GetChannelProxy().GetChannel<FMovieSceneFloatChannel>(0) : nullptr;
                    float Opacity = 1.0f;
                    if (Channel && Channel->Evaluate(Time, Opacity))
                    {
                        return FMath::Clamp(Opacity, 0.0f, 1.0f);
                    }
                }
            }
        }
    }
    return 1.0f;
}

UTerInventoryPlayerWidget::UTerInventoryPlayerWidget(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    SocketCameraProfiles.Add(TerEquipmentSlotTags::CharacterModule_Torso, TerCameraTags::Profile_UI_Inventory_Equipment_Torso1);
    SocketCameraProfiles.Add(TerEquipmentSlotTags::CharacterModule_Arm, TerCameraTags::Profile_UI_Inventory_Equipment_Arm1);
    SocketCameraProfiles.Add(TerEquipmentSlotTags::CharacterModule_Leg, TerCameraTags::Profile_UI_Inventory_Equipment_Leg1);
}

void UTerInventoryPlayerWidget::NativeConstruct()
{
    Super::NativeConstruct();
    if (EquippedModuleInfo)
    {
        EquippedModuleInfo->SetCardBackgrounds(EquippedCardBackground, SelectedCardBackground);
    }
    if (SelectedModuleInfo)
    {
        SelectedModuleInfo->SetCardBackgrounds(EquippedCardBackground, SelectedCardBackground);
    }
    MenuOwner = GetTypedOuter<UTerInventoryScreen>();
    UnbindModuleInputs();
    BindModuleInputs();
    UpdateInventoryKeyHints(CurrentModulePhase);
    if (MenuOwner.IsValid())
    {
        MenuOwner->OnActivated().AddUObject(this, &ThisClass::HandleMenuActivated);
        MenuOwner->OnDeactivated().AddUObject(this, &ThisClass::EndBodyOutline);
        MenuOwner->OnDeactivated().AddUObject(this, &ThisClass::ClearModuleHover);
        MenuOwner->OnDeactivated().AddUObject(this, &ThisClass::RestoreInventoryListOpacity);
    }
    OnNativeVisibilityChanged.AddUObject(this, &ThisClass::HandleVisibilityChanged);
    HandleMenuActivated();
}

void UTerInventoryPlayerWidget::NativeDestruct()
{
    RestoreInventoryListOpacity();
    ClearModuleHover();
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
    EndBodyOutline();
    Super::NativeDestruct();
}

void UTerInventoryPlayerWidget::HandleMenuActivated()
{
    if (IsDesignTime() || !IsVisible() || (MenuOwner.IsValid() && !MenuOwner->IsActivated()))
    {
        return;
    }
    for (UTerKeyHintWidget* Hint : {InventoryPreviousModuleHint.Get(), InventoryModuleLeft.Get()})
    {
        if (Hint)
        {
            Hint->SetPlayerMappingName(TerInventoryNavigation::PreviousMapping);
        }
    }
    for (UTerKeyHintWidget* Hint : {InventoryNextModuleHint.Get(), InventoryModuleRight.Get()})
    {
        if (Hint)
        {
            Hint->SetPlayerMappingName(TerInventoryNavigation::NextMapping);
        }
    }
    BeginBodyOutline();
}

void UTerInventoryPlayerWidget::HandleVisibilityChanged(ESlateVisibility NewVisibility)
{
    if (NewVisibility == ESlateVisibility::Collapsed || NewVisibility == ESlateVisibility::Hidden)
    {
        ClearModuleHover();
        EndBodyOutline();
    }
    else
    {
        HandleMenuActivated();
    }
}

void UTerInventoryPlayerWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
    Super::NativeTick(Geometry, DeltaTime);
    UpdateModuleDock(DeltaTime);
    if (ModuleDockStage == EModuleDockStage::Focused)
    {
        // --- 목록이 열린 뒤 레이아웃이 재배치돼도 도킹 앵커를 따라간다.
        UpdateModuleLinkFrames(true);
    }
    UpdateModuleHover(DeltaTime);
    UpdateModuleSocketClose(DeltaTime);
    UpdateSelectionIndicator(DeltaTime);
    UpdateInventorySelectionBar(DeltaTime);
    UpdateEquipmentPowerGauge(DeltaTime);
    UpdatePendingSocketFocus();
    if (PendingInventoryListOpacity.IsSet())
    {
        UpdateInventoryItemsEntrance();
    }
    const APlayerController* Player = GetOwningPlayer();
    if (!bShowBodyLeaders || !IsVisible() || !Player
        || (MenuOwner.IsValid() && !MenuOwner->IsActivated()))
    {
        EndBodyOutline();
        return;
    }
    if (BodyOutlinePawn.Get() != Player->GetPawn())
    {
        EndBodyOutline();
    }
    if (!BodyOutlineMID)
    {
        BeginBodyOutline();
    }
    UpdateBodyOutline();
}

void UTerInventoryPlayerWidget::ReplayInventoryText()
{
    for (FName Name : RevealTextNames)
    {
        UTerUIEffectLibrary::RevealWidgetText(this, Cast<UTextBlock>(GetWidgetFromName(Name)), TextReveal);
    }
}
