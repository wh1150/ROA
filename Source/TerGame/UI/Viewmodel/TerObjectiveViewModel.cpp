#include "UI/Viewmodel/TerObjectiveViewModel.h"

#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "World/Objective/TerObjectiveTrackerComponent.h"

namespace TerObjectiveViewModelPrivate
{
	void FillEntryPresentation(FTerObjectiveViewEntry& Entry, const FTerObjectiveRow& Row)
	{
		FFormatNamedArguments Arguments;
		Arguments.Add(TEXT("Count"), FText::AsNumber(Entry.Count));
		Arguments.Add(TEXT("RequiredCount"), FText::AsNumber(Entry.RequiredCount));
		Entry.Title = FText::Format(Row.Title, Arguments);
		Entry.Description = FText::Format(Row.Description, Arguments);
		Entry.MarkerTargetId = Row.MarkerTargetId.IsNone() ? Row.TargetId : Row.MarkerTargetId;

		switch (Row.CountDisplay)
		{
		case ETerObjectiveCountDisplay::Auto:
			Entry.bShowCount = Entry.RequiredCount >= 2;
			break;
		case ETerObjectiveCountDisplay::Always:
			Entry.bShowCount = true;
			break;
		case ETerObjectiveCountDisplay::Hidden:
			Entry.bShowCount = false;
			break;
		}
	}
}

bool UTerObjectiveViewModel::StartListening(APlayerController* PlayerController)
{
	StopListening();
	APlayerState* PlayerState = PlayerController ? PlayerController->PlayerState : nullptr;
	UTerObjectiveTrackerComponent* Source = PlayerState
		? PlayerState->FindComponentByClass<UTerObjectiveTrackerComponent>() : nullptr;
	if (!Source)
	{
		return false;
	}
	Tracker = Source;
	ObjectivesChangedHandle = Source->OnObjectivesChanged.AddUObject(this, &ThisClass::HandleObjectivesChanged);
	HandleObjectivesChanged();
	return true;
}

void UTerObjectiveViewModel::StopListening()
{
	if (UTerObjectiveTrackerComponent* Source = Tracker.Get())
	{
		Source->OnObjectivesChanged.Remove(ObjectivesChangedHandle);
	}
	ObjectivesChangedHandle.Reset();
	Tracker.Reset();
	PendingReleases.Reset();
	bRebuildRequested = false;
	Entries.Reset();
}

void UTerObjectiveViewModel::BeginDestroy()
{
	StopListening();
	Super::BeginDestroy();
}

void UTerObjectiveViewModel::HandleObjectivesChanged()
{
	bRebuildRequested = true;
	ProcessPendingChanges();
}

void UTerObjectiveViewModel::ReleaseCompleted(FName ObjectiveId)
{
	PendingReleases.Add(ObjectiveId);
	ProcessPendingChanges();
}

void UTerObjectiveViewModel::ProcessPendingChanges()
{
	if (bProcessingChanges)
	{
		return;
	}
	TGuardValue<bool> ProcessingGuard(bProcessingChanges, true);
	while (bRebuildRequested || !PendingReleases.IsEmpty())
	{
		bool bChanged = false;
		if (bRebuildRequested)
		{
			bRebuildRequested = false;
			RebuildEntries();
			bChanged = true;
		}
		if (!PendingReleases.IsEmpty())
		{
			bChanged |= Entries.RemoveAll([this](const FTerObjectiveViewEntry& Entry)
			{
				return Entry.bCompleted && PendingReleases.Contains(Entry.ObjectiveId);
			}) > 0;
			PendingReleases.Reset();
		}
		if (bChanged)
		{
			UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Entries);
		}
	}
}

void UTerObjectiveViewModel::RebuildEntries()
{
	const UTerObjectiveTrackerComponent* Source = Tracker.Get();
	if (!Source)
	{
		return;
	}
	const TArray<FTerObjectiveProgress>& Active = Source->GetActiveObjectives();
	TArray<FTerObjectiveViewEntry> Rebuilt;
	TSet<FName> Included;
	for (const FTerObjectiveViewEntry& Previous : Entries)
	{
		const FTerObjectiveRow* Row = Source->FindRow(Previous.ObjectiveId);
		if (!Row)
		{
			continue;
		}
		const FTerObjectiveProgress* Progress = Active.FindByPredicate([&Previous](const FTerObjectiveProgress& Value)
		{
			return Value.ObjectiveId == Previous.ObjectiveId;
		});
		FTerObjectiveViewEntry Entry = Previous;
		if (Progress)
		{
			Entry.Count = Progress->Count;
			Entry.bCompleted = false;
		}
		else if (Source->IsCompleted(Entry.ObjectiveId))
		{
			Entry.bCompleted = true;
			Entry.Count = Entry.RequiredCount;
		}
		else if (!Entry.bCompleted)
		{
			continue;
		}
		TerObjectiveViewModelPrivate::FillEntryPresentation(Entry, *Row);
		Included.Add(Entry.ObjectiveId);
		Rebuilt.Add(MoveTemp(Entry));
	}
	for (const FTerObjectiveProgress& Progress : Active)
	{
		const FTerObjectiveRow* Row = Source->FindRow(Progress.ObjectiveId);
		if (!Row || Included.Contains(Progress.ObjectiveId))
		{
			continue;
		}
		FTerObjectiveViewEntry& Entry = Rebuilt.AddDefaulted_GetRef();
		Entry.ObjectiveId = Progress.ObjectiveId;
		Entry.Count = Progress.Count;
		Entry.RequiredCount = Row->RequiredCount;
		Entry.TargetId = Row->TargetId;
		Entry.bShowMarker = Row->bShowMarker;
		TerObjectiveViewModelPrivate::FillEntryPresentation(Entry, *Row);
	}
	Entries = MoveTemp(Rebuilt);
}
