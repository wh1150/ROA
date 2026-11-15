#include "UI/Objective/TerObjectivePanelWidget.h"

#include "Components/DynamicEntryBox.h"
#include "UI/Objective/TerObjectiveEntryWidget.h"
#include "UI/Viewmodel/TerObjectiveViewModel.h"

void UTerObjectivePanelWidget::NativeConstruct()
{
	Super::NativeConstruct();
	ObjectiveViewModel = NewObject<UTerObjectiveViewModel>(this);
	ObjectiveViewModel->AddFieldValueChangedDelegate(
		UTerObjectiveViewModel::FFieldNotificationClassDescriptor::Objectives,
		INotifyFieldValueChanged::FFieldValueChangedDelegate::CreateUObject(this, &ThisClass::HandleObjectivesChanged));
	ObjectiveViewModel->StartListening(GetOwningPlayer());
	RefreshObjectives();
}

void UTerObjectivePanelWidget::NativeDestruct()
{
	if (ObjectiveViewModel)
	{
		ObjectiveViewModel->RemoveAllFieldValueChangedDelegates(this);
		ObjectiveViewModel->StopListening();
		ObjectiveViewModel = nullptr;
	}
	Entries.Reset();
	if (ObjectiveEntries)
	{
		ObjectiveEntries->Reset();
	}
	Super::NativeDestruct();
}

void UTerObjectivePanelWidget::HandleObjectivesChanged(UObject* ViewModel, UE::FieldNotification::FFieldId FieldId)
{
	RefreshObjectives();
}

void UTerObjectivePanelWidget::RefreshObjectives()
{
	const bool bHasObjectives = ObjectiveViewModel && !ObjectiveViewModel->Objectives.IsEmpty();
	SetVisibility(bHasObjectives ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	if (!ObjectiveEntries || !ObjectiveViewModel)
	{
		return;
	}
	const TArray<FTerObjectiveChangedMessage> Snapshots = ObjectiveViewModel->Objectives;
	TSet<FGuid> Visible;
	for (const FTerObjectiveChangedMessage& Snapshot : Snapshots)
	{
		Visible.Add(Snapshot.RequestId);
	}
	for (auto It = Entries.CreateIterator(); It; ++It)
	{
		if (!Visible.Contains(It.Key()))
		{
			ObjectiveEntries->RemoveEntry(It.Value());
			It.RemoveCurrent();
		}
	}
	for (const FTerObjectiveChangedMessage& Snapshot : Snapshots)
	{
		UTerObjectiveEntryWidget* Entry = Entries.FindRef(Snapshot.RequestId);
		if (!Entry)
		{
			Entry = ObjectiveEntries->CreateEntry<UTerObjectiveEntryWidget>();
			if (Entry)
			{
				Entries.Add(Snapshot.RequestId, Entry);
			}
		}
		if (Entry)
		{
			Entry->SetObjective(Snapshot);
		}
	}
}
