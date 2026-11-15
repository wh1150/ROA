#include "World/Objective/TerObjectiveTrackerComponent.h"

#include "Engine/World.h"
#include "Save/TerSaveSectionSerialization.h"
#include "World/Objective/TerObjectiveSettings.h"

FName UTerObjectiveTrackerComponent::GetSaveCategory() const
{
	return FName(TEXT("Player"));
}

FName UTerObjectiveTrackerComponent::GetSaveSectionName() const
{
	return FName(TEXT("Objectives"));
}

int32 UTerObjectiveTrackerComponent::GetSaveSectionVersion() const
{
	return 1;
}

bool UTerObjectiveTrackerComponent::CaptureSaveData(FString& OutDataJson, FString& OutError) const
{
	FTerObjectiveSaveData Data;
	Data.Completed = CompletedMain.Array();
	Data.Completed.Sort(FNameLexicalLess());
	for (const auto& Pair : Entries)
	{
		const FTerObjectiveChangedMessage& Snapshot = Pair.Value.Snapshot;
		if (Snapshot.Layer != ETerObjectiveLayer::Main || Snapshot.State == ETerObjectiveState::Completed)
		{
			continue;
		}
		FTerObjectiveSaveEntry& Entry = Data.Active.AddDefaulted_GetRef();
		Entry.ObjectiveId = Snapshot.ObjectiveId;
		for (const FTerObjectiveSubSnapshot& Sub : Snapshot.SubObjectives)
		{
			FTerObjectiveSubSave& SavedSub = Entry.SubObjectives.AddDefaulted_GetRef();
			SavedSub.Key = Sub.Key;
			SavedSub.CurrentCount = Sub.CurrentCount;
			SavedSub.bSatisfied = Sub.bSatisfied;
		}
	}
	return FTerSaveSectionSerialization::StructToJson(FTerObjectiveSaveData::StaticStruct(), &Data, OutDataJson, OutError);
}

bool UTerObjectiveTrackerComponent::MigrateSaveData(int32 FromVersion, FString& InOutDataJson, FString& OutError)
{
	// v1 is the first schema. Older saves have no section and use bResetToDefault instead.
	OutError = FString::Printf(TEXT("Unsupported Player.Objectives migration from version %d."), FromVersion);
	return false;
}

bool UTerObjectiveTrackerComponent::CollectSaveAssets(const FString& DataJson, bool bResetToDefault,
	const FTerSaveAssetCollectionContext& Context, FTerSaveAssetRequests& OutRequests, FString& OutError) const
{
	if (bResetToDefault)
	{
		return true;
	}
	FTerObjectiveSaveData Data;
	if (!FTerSaveSectionSerialization::JsonToStruct(DataJson, FTerObjectiveSaveData::StaticStruct(), &Data, OutError))
	{
		return false;
	}
	if (Data.Active.IsEmpty() && Data.Completed.IsEmpty())
	{
		return true;
	}
	const FSoftObjectPath Path = GetDefault<UTerObjectiveSettings>()->ObjectiveTable.ToSoftObjectPath();
	if (!Path.IsValid())
	{
		OutError = TEXT("Player.Objectives requires the configured Objective table to restore saved objectives.");
		return false;
	}
	OutRequests.RequiredPaths.AddUnique(Path);
	return true;
}

bool UTerObjectiveTrackerComponent::PrepareSaveData(const FString& DataJson, bool bResetToDefault, FString& OutError)
{
	DiscardPreparedSaveData();
	if (bResetToDefault)
	{
		bHasPreparedData = true;
		return true;
	}
	FTerObjectiveSaveData Data;
	if (!FTerSaveSectionSerialization::JsonToStruct(DataJson, FTerObjectiveSaveData::StaticStruct(), &Data, OutError))
	{
		return false;
	}
	if (Data.Active.Num() > 1)
	{
		OutError = TEXT("Player.Objectives supports one active main objective.");
		return false;
	}
	TSet<FName> CompletedIds;
	for (FName Id : Data.Completed)
	{
		const FTerObjectiveRow* Row = FindRow(Id);
		if (Id.IsNone() || CompletedIds.Contains(Id) || !Row || !Row->Validate(OutError))
		{
			OutError = FString::Printf(TEXT("Invalid, duplicate or missing completed objective '%s'."), *Id.ToString());
			return false;
		}
		CompletedIds.Add(Id);
	}
	for (const FTerObjectiveSaveEntry& Saved : Data.Active)
	{
		const FTerObjectiveRow* Row = FindRow(Saved.ObjectiveId);
		if (Saved.ObjectiveId.IsNone() || CompletedIds.Contains(Saved.ObjectiveId) || !Row
			|| !Row->Validate(OutError) || Row->SubObjectives.Num() != Saved.SubObjectives.Num())
		{
			OutError = FString::Printf(TEXT("Saved objective '%s' no longer matches its DT row."), *Saved.ObjectiveId.ToString());
			return false;
		}
		FTerTrackedObjective Entry = MakeEntry(Saved.ObjectiveId, ETerObjectiveLayer::Main, {}, *Row);
		TSet<FName> Keys;
		for (const FTerObjectiveSubSave& SavedSub : Saved.SubObjectives)
		{
			FTerObjectiveSubSnapshot* Sub = Entry.Snapshot.SubObjectives.FindByPredicate([&SavedSub](const FTerObjectiveSubSnapshot& Value)
			{
				return Value.Key == SavedSub.Key;
			});
			if (!Sub || Keys.Contains(SavedSub.Key) || SavedSub.CurrentCount < 0
				|| SavedSub.CurrentCount > FMath::Max(1, Sub->TargetCount)
				|| SavedSub.bSatisfied != (SavedSub.CurrentCount == FMath::Max(1, Sub->TargetCount)))
			{
				OutError = FString::Printf(TEXT("Invalid saved sub-objective '%s/%s'."),
					*Saved.ObjectiveId.ToString(), *SavedSub.Key.ToString());
				return false;
			}
			Keys.Add(SavedSub.Key);
			Sub->CurrentCount = SavedSub.CurrentCount;
			Sub->bSatisfied = SavedSub.bSatisfied;
		}
		UpdateState(Entry);
		PreparedEntries.Add(MoveTemp(Entry));
	}
	PreparedCompleted = MoveTemp(Data.Completed);
	bHasPreparedData = true;
	return true;
}

bool UTerObjectiveTrackerComponent::ValidatePreparedSaveData(FString& OutError) const
{
	if (!bHasPreparedData)
	{
		OutError = TEXT("Player.Objectives has no prepared data.");
		return false;
	}
	return true;
}

void UTerObjectiveTrackerComponent::ApplyPreparedSaveData()
{
	if (!bHasPreparedData || bEndingPlay)
	{
		return;
	}
	StopObservers();
	TArray<FGuid> Ids;
	Entries.GetKeys(Ids);
	for (FGuid Id : Ids)
	{
		RemoveEntry(Id);
	}
	CompletedMain.Reset();
	for (FName Id : PreparedCompleted)
	{
		CompletedMain.Add(Id);
	}
	for (const FTerTrackedObjective& Entry : PreparedEntries)
	{
		Entries.Add(Entry.Snapshot.RequestId, Entry);
	}
	// Bind and notify only after every save participant has applied successfully.
}

void UTerObjectiveTrackerComponent::HandleSectionsApplied()
{
	ObjectiveTable = GetDefault<UTerObjectiveSettings>()->ObjectiveTable.Get();
	RebindObservers();
	TArray<FGuid> Ids;
	Entries.GetKeys(Ids);
	for (FGuid Id : Ids)
	{
		if (const FTerTrackedObjective* Entry = Entries.Find(Id))
		{
			Publish(Entry->Snapshot);
		}
	}
	OnChanged.Broadcast();
}

void UTerObjectiveTrackerComponent::DiscardPreparedSaveData()
{
	PreparedEntries.Reset();
	PreparedCompleted.Reset();
	bHasPreparedData = false;
}
