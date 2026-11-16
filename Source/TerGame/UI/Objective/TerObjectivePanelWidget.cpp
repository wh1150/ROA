#include "UI/Objective/TerObjectivePanelWidget.h"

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
	EntryWidgets.Reset();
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
	SetVisibility(Snapshot.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	TSet<FName> Visible;
	for (const FTerObjectiveViewEntry& Entry : Snapshot)
	{
		Visible.Add(Entry.ObjectiveId);
	}
	for (auto It = EntryWidgets.CreateIterator(); It; ++It)
	{
		if (!Visible.Contains(It.Key()))
		{
			ObjectiveEntries->RemoveEntry(It.Value());
			It.RemoveCurrent();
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
			}
		}
		if (Widget)
		{
			Widget->SetEntry(Entry, ObjectiveViewModel);
		}
	}
}
