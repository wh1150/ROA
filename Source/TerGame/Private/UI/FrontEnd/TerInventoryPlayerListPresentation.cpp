#include "UI/FrontEnd/TerInventoryPlayerWidget.h"

#include "Animation/WidgetAnimation.h"
#include "Channels/MovieSceneChannelProxy.h"
#include "Channels/MovieSceneFloatChannel.h"
#include "Components/Image.h"
#include "Components/ListView.h"
#include "Components/PanelWidget.h"
#include "Curves/CurveFloat.h"
#include "MovieScene.h"
#include "MovieSceneSection.h"
#include "MovieSceneTrack.h"
#include "UI/FrontEnd/TerInventoryItemEntryWidget.h"
#include "UI/Viewmodel/TerEquipmentViewModel.h"

// --- 목록 등장과 공용 선택 바 -----------------------------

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

// --- 목록을 가린 상태에서 새 모듈의 선택과 행 생성이 끝날 때까지 기다린다.
void UTerInventoryPlayerWidget::RequestInventoryItemsEntrance()
{
    if (!InventoryList || PendingInventoryListOpacity.IsSet())
    {
        return;
    }
    PendingInventoryListOpacity = InventoryList->GetRenderOpacity();
    InventoryList->SetRenderOpacity(0.0f);
}

void UTerInventoryPlayerWidget::UpdateInventoryItemsEntrance()
{
    if (!InventoryList || InventoryList->IsRefreshPending()
        || PendingDockPhase != ETerInventoryModulePhase::None
        || (ModuleDockStage != EModuleDockStage::Overview && ModuleDockStage != EModuleDockStage::Focused))
    {
        return;
    }
    if (ModuleDockStage == EModuleDockStage::Focused && ShouldShowModuleSockets() && ModuleSocketList
        && (!bSocketListOpenRequested
            || (SelectedModuleSocketIndex == INDEX_NONE && ModuleSocketList->GetNumItems() > 0)))
    {
        return;
    }
    const TArray<UUserWidget*>& DisplayedEntries = InventoryList->GetDisplayedEntryWidgets();
    if (DisplayedEntries.IsEmpty() && InventoryList->GetNumItems() > 0)
    {
        return;
    }

    TArray<TPair<int32, UTerInventoryItemEntryWidget*>, TInlineAllocator<16>> OrderedEntries;
    for (UUserWidget* Widget : DisplayedEntries)
    {
        if (UTerInventoryItemEntryWidget* Entry = Cast<UTerInventoryItemEntryWidget>(Widget))
        {
            const int32 ItemIndex = InventoryList->GetIndexForItem(Entry->GetListItem());
            if (ItemIndex != INDEX_NONE)
            {
                OrderedEntries.Emplace(ItemIndex, Entry);
            }
        }
    }
    OrderedEntries.Sort();
    for (int32 Index = 0; Index < OrderedEntries.Num(); ++Index)
    {
        OrderedEntries[Index].Value->PlayStaggeredItemEntrance(Index);
    }
    RestoreInventoryListOpacity();
}

void UTerInventoryPlayerWidget::RestoreInventoryListOpacity()
{
    if (InventoryList && PendingInventoryListOpacity.IsSet())
    {
        InventoryList->SetRenderOpacity(PendingInventoryListOpacity.GetValue());
    }
    PendingInventoryListOpacity.Reset();
}

void UTerInventoryPlayerWidget::ClearInventorySelection()
{
    // --- 모듈 화면을 떠날 때 목록의 선택 표시와 정보 데이터도 함께 해제한다.
    if (InventoryList)
    {
        InventoryList->ClearSelection();
    }
    HandleInventoryBarSelectionChanged(nullptr);
    if (EquipmentViewModel && EquipmentViewModel->SelectedInventoryItem)
    {
        EquipmentViewModel->SelectInventoryItem(nullptr);
    }
}

// --- 목록 위의 선택 바 하나를 현재 선택 행에 맞춘다.
void UTerInventoryPlayerWidget::HandleInventoryBarSelectionChanged(UObject* Item)
{
    if (InventorySelectionBarItem.Get() == Item)
    {
        return;
    }

    const TOptional<FVector2D> PreviousPosition = InventorySelectionBarPosition;
    if (!Item && PreviousPosition.IsSet() && WGA_SelectionBar_Disappear)
    {
        InventorySelectionBarItem.Reset();
        InventorySelectionBarBlinkElapsed = 0.0f;
        bInventorySelectionBarAppearing = false;
        bInventorySelectionBarDisappearing = true;
        return;
    }
    ResetInventorySelectionBar();
    InventorySelectionBarItem = Item;
    if (Item)
    {
        InventorySelectionBarStart = PreviousPosition;
        InventorySelectionBarPosition = PreviousPosition;
        bInventorySelectionBarAppearing = !PreviousPosition.IsSet() && WGA_SelectionBar_Appear;
    }
}

void UTerInventoryPlayerWidget::HandleInventoryBarEntryReleased(UUserWidget& Entry)
{
    if (InventorySelectionBarEntry.Get() == &Entry && !bInventorySelectionBarDisappearing)
    {
        UObject* SelectedItem = InventorySelectionBarItem.Get();
        ResetInventorySelectionBar();
        InventorySelectionBarItem = SelectedItem;
    }
}

void UTerInventoryPlayerWidget::UpdateInventorySelectionBar(float DeltaTime)
{
    if (!InventorySelectionIndicator || !InventoryList)
    {
        return;
    }
    if (bInventorySelectionBarDisappearing)
    {
        InventorySelectionBarBlinkElapsed += DeltaTime;
        if (!WGA_SelectionBar_Disappear || InventorySelectionBarBlinkElapsed
            >= WGA_SelectionBar_Disappear->GetEndTime() - WGA_SelectionBar_Disappear->GetStartTime())
        {
            ResetInventorySelectionBar();
        }
        else
        {
            InventorySelectionIndicator->SetRenderOpacity(InventoryList->GetRenderOpacity() * GetInventorySelectionBlinkOpacity());
        }
        return;
    }
    if (!InventorySelectionBarItem.IsValid())
    {
        return;
    }

    UTerInventoryItemEntryWidget* Entry = InventoryList->GetEntryWidgetFromItem<UTerInventoryItemEntryWidget>(
        InventorySelectionBarItem.Get());
    const UWidget* Anchor = Entry ? Entry->GetSelectionAnchor() : nullptr;
    const UPanelWidget* Overlay = InventorySelectionIndicator->GetParent();
    if (!Anchor || !Overlay || Anchor->GetCachedGeometry().GetLocalSize().IsNearlyZero()
        || Overlay->GetCachedGeometry().GetLocalSize().IsNearlyZero())
    {
        InventorySelectionIndicator->SetVisibility(ESlateVisibility::Hidden);
        return;
    }

    InventorySelectionBarEntry = Entry;
    const FGeometry& OverlayGeometry = Overlay->GetCachedGeometry();
    const FGeometry& AnchorGeometry = Anchor->GetCachedGeometry();
    const FVector2D AnchorSize = AnchorGeometry.GetLocalSize();
    const FVector2D Top = OverlayGeometry.AbsoluteToLocal(AnchorGeometry.LocalToAbsolute(FVector2D::ZeroVector));
    const FVector2D Bottom = OverlayGeometry.AbsoluteToLocal(AnchorGeometry.LocalToAbsolute(AnchorSize));
    if (Bottom.Y <= 0.0 || Top.Y >= OverlayGeometry.GetLocalSize().Y)
    {
        InventorySelectionIndicator->SetVisibility(ESlateVisibility::Hidden);
        return;
    }

    // --- 프레임의 세로 중심을 바의 중심에 맞춘다. 목록 왼쪽 여백은 유지한다.
    const FVector2D AnchorCenter = OverlayGeometry.AbsoluteToLocal(
        AnchorGeometry.LocalToAbsolute(FVector2D(0.0, AnchorSize.Y * 0.5)));
    const FVector2D Target(0.0, AnchorCenter.Y - InventorySelectionIndicator->GetDesiredSize().Y * 0.5);
    const bool bWasVisible = InventorySelectionIndicator->IsVisible();
    FVector2D Position = Target;
    if (InventorySelectionBarStart.IsSet() && InventorySelectionBarElapsed < InventorySelectionMoveDuration)
    {
        const float Progress = InventorySelectionBarElapsed / InventorySelectionMoveDuration;
        const UCurveFloat* MoveCurve = InventorySelectionMoveCurve ? InventorySelectionMoveCurve.Get() : SocketSelectionMoveCurve.Get();
        const float Alpha = Progress <= 0.0f ? 0.0f : (MoveCurve
            ? MoveCurve->GetFloatValue(Progress) : FMath::InterpEaseOut(0.0f, 1.0f, Progress, 3.0f));
        Position = FMath::Lerp(InventorySelectionBarStart.GetValue(), Target, Alpha);
        InventorySelectionBarElapsed = FMath::Min(InventorySelectionBarElapsed + DeltaTime, InventorySelectionMoveDuration);
    }
    if (bWasVisible && bInventorySelectionBarAppearing && WGA_SelectionBar_Appear)
    {
        InventorySelectionBarBlinkElapsed += DeltaTime;
        bInventorySelectionBarAppearing = InventorySelectionBarBlinkElapsed
            < WGA_SelectionBar_Appear->GetEndTime() - WGA_SelectionBar_Appear->GetStartTime();
    }

    InventorySelectionBarPosition = Position;
    if (InventorySelectionIndicator->GetRenderTransform().Translation != Position)
    {
        InventorySelectionIndicator->SetRenderTranslation(Position);
    }
    const float Opacity = InventoryList->GetRenderOpacity() * Entry->GetRenderOpacity() * GetInventorySelectionBlinkOpacity();
    if (InventorySelectionIndicator->GetRenderOpacity() != Opacity)
    {
        InventorySelectionIndicator->SetRenderOpacity(Opacity);
    }
    if (!bWasVisible)
    {
        InventorySelectionIndicator->SetVisibility(ESlateVisibility::HitTestInvisible);
    }
}

void UTerInventoryPlayerWidget::ResetInventorySelectionBar()
{
    if (InventorySelectionIndicator)
    {
        InventorySelectionIndicator->SetVisibility(ESlateVisibility::Hidden);
    }
    InventorySelectionBarEntry.Reset();
    InventorySelectionBarItem.Reset();
    InventorySelectionBarPosition.Reset();
    InventorySelectionBarStart.Reset();
    InventorySelectionBarElapsed = 0.0f;
    InventorySelectionBarBlinkElapsed = 0.0f;
    bInventorySelectionBarAppearing = false;
    bInventorySelectionBarDisappearing = false;
}

