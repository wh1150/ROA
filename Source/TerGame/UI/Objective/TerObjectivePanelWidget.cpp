#include "UI/Objective/TerObjectivePanelWidget.h"

#include "Animation/WidgetAnimation.h"
#include "Components/DynamicEntryBox.h"
#include "UI/Objective/TerObjectiveEntryWidget.h"
#include "UI/Viewmodel/TerObjectiveViewModel.h"

void UTerObjectivePanelWidget::NativeConstruct()
{
	Super::NativeConstruct();
	ObjectiveViewModel = NewObject<UTerObjectiveViewModel>(this);
	ObjectiveViewModel->AddFieldValueChangedDelegate(
		UTerObjectiveViewModel::FFieldNotificationClassDescriptor::Entries,
		INotifyFieldValueChanged::FFieldValueChangedDelegate::CreateUObject(this, &ThisClass::HandleEntriesChanged));
	ObjectiveViewModel->StartListening(GetOwningPlayer());
	RefreshEntries();
}

void UTerObjectivePanelWidget::NativeDestruct()
{
	if (ObjectiveViewModel)
	{
		ObjectiveViewModel->RemoveAllFieldValueChangedDelegates(this);
		ObjectiveViewModel->StopListening();
		ObjectiveViewModel = nullptr;
	}
	if (PanelDisappear && bPanelFoldBound)
	{
		UnbindAllFromAnimationFinished(PanelDisappear);
	}
	bPanelFoldBound = false;
	bPanelFolding = false;
	bPanelFolded = false;
	EntryWidgets.Reset();
	LeavingWidgets.Reset();
	if (ObjectiveEntries)
	{
		ObjectiveEntries->Reset();
	}
	Super::NativeDestruct();
}

void UTerObjectivePanelWidget::HandleEntriesChanged(UObject* ViewModel, UE::FieldNotification::FFieldId FieldId)
{
	RefreshEntries();
}

void UTerObjectivePanelWidget::RefreshEntries()
{
	if (!ObjectiveEntries || !ObjectiveViewModel)
	{
		return;
	}
	const TArray<FTerObjectiveViewEntry> Snapshot = ObjectiveViewModel->Entries;
	const bool bHadLines = !EntryWidgets.IsEmpty();
	TSet<FName> Visible;
	for (const FTerObjectiveViewEntry& Entry : Snapshot)
	{
		Visible.Add(Entry.ObjectiveId);
	}
	for (auto It = EntryWidgets.CreateIterator(); It; ++It)
	{
		if (!Visible.Contains(It.Key()))
		{
			UTerObjectiveEntryWidget* Leaving = It.Value();
			It.RemoveCurrent();
			// A leaving line plays its disappear and closes its box first; without those it is removed now.
			if (Leaving && Leaving->PlayLeave(FTerObjectiveEntryLeft::CreateUObject(this, &ThisClass::HandleEntryLeft)))
			{
				LeavingWidgets.Add(Leaving);
			}
			else if (Leaving)
			{
				ObjectiveEntries->RemoveEntry(Leaving);
			}
		}
	}
	for (const FTerObjectiveViewEntry& Entry : Snapshot)
	{
		UTerObjectiveEntryWidget* Widget = EntryWidgets.FindRef(Entry.ObjectiveId);
		if (!Widget)
		{
			Widget = ObjectiveEntries->CreateEntry<UTerObjectiveEntryWidget>();
			if (Widget)
			{
				EntryWidgets.Add(Entry.ObjectiveId, Widget);
				Widget->SetEntry(Entry, ObjectiveViewModel);
				Widget->PlayAppear();
				continue;
			}
		}
		if (Widget)
		{
			Widget->SetEntry(Entry, ObjectiveViewModel);
		}
	}

	if (!EntryWidgets.IsEmpty())
	{
		UnfoldPanel();
	}
	else if (bHadLines)
	{
		// The last objective just left: the whole panel folds away together with it.
		FoldPanel();
	}
	UpdatePanelVisibility();
}

void UTerObjectivePanelWidget::FoldPanel()
{
	if (!PanelDisappear || bPanelFolding || bPanelFolded)
	{
		return;
	}
	if (!bPanelFoldBound)
	{
		FWidgetAnimationDynamicEvent Finished;
		Finished.BindDynamic(this, &ThisClass::HandlePanelAnimationFinished);
		BindToAnimationFinished(PanelDisappear, Finished);
		bPanelFoldBound = true;
	}
	bPanelFolding = true;
	PlayAnimation(PanelDisappear);
}

void UTerObjectivePanelWidget::UnfoldPanel()
{
	if (!PanelDisappear || (!bPanelFolding && !bPanelFolded))
	{
		return;
	}
	// Mid-fold: turn the running fold around. Fully folded: play it backwards from the end.
	if (bPanelFolding && IsAnimationPlaying(PanelDisappear))
	{
		ReverseAnimation(PanelDisappear);
	}
	else
	{
		PlayAnimationReverse(PanelDisappear);
	}
	bPanelFolding = false;
	bPanelFolded = false;
}

void UTerObjectivePanelWidget::HandlePanelAnimationFinished()
{
	if (bPanelFolding)
	{
		bPanelFolding = false;
		bPanelFolded = true;
	}
	UpdatePanelVisibility();
}

void UTerObjectivePanelWidget::HandleEntryLeft(UTerObjectiveEntryWidget* Widget)
{
	if (LeavingWidgets.Remove(Widget) == 0)
	{
		return;
	}
	if (ObjectiveEntries)
	{
		ObjectiveEntries->RemoveEntry(Widget);
	}
	UpdatePanelVisibility();
}

void UTerObjectivePanelWidget::UpdatePanelVisibility()
{
	// Stays visible while a leaving line is still closing.
	const bool bHasLines = !EntryWidgets.IsEmpty() || !LeavingWidgets.IsEmpty() || bPanelFolding;
	SetVisibility(bHasLines ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
}
