#include "World/Objective/TerObjectiveTrackerComponent.h"

#include "Save/TerSaveSectionSerialization.h"

FName UTerObjectiveTrackerComponent::GetSaveCategory() const
{
	return FName(TEXT("Player"));
}

FName UTerObjectiveTrackerComponent::GetSaveSectionName() const
{
	return FName(TEXT("ObjectiveProgress"));
}

int32 UTerObjectiveTrackerComponent::GetSaveSectionVersion() const
{
	return 1;
}

bool UTerObjectiveTrackerComponent::CaptureSaveData(FString& OutDataJson, FString& OutError) const
{
	FTerObjectiveSaveData Data;
	Data.Active = Active;
	Data.Completed = Completed.Array();
	return FTerSaveSectionSerialization::StructToJson(FTerObjectiveSaveData::StaticStruct(), &Data, OutDataJson, OutError);
}

bool UTerObjectiveTrackerComponent::CollectSaveAssets(const FString& DataJson, bool bResetToDefault,
	const FTerSaveAssetCollectionContext& Context, FTerSaveAssetRequests& OutRequests, FString& OutError) const
{
	return true;
}

bool UTerObjectiveTrackerComponent::PrepareSaveData(const FString& DataJson, bool bResetToDefault, FString& OutError)
{
	DiscardPreparedSaveData();
	if (!bResetToDefault && !FTerSaveSectionSerialization::JsonToStruct(
		DataJson, FTerObjectiveSaveData::StaticStruct(), &PreparedSaveData, OutError))
	{
		return false;
	}
	bHasPreparedSaveData = true;
	return true;
}

bool UTerObjectiveTrackerComponent::ValidatePreparedSaveData(FString& OutError) const
{
	return bHasPreparedSaveData;
}

void UTerObjectiveTrackerComponent::ApplyPreparedSaveData()
{
	check(bHasPreparedSaveData);
	Active = PreparedSaveData.Active;
	Completed.Reset();
	for (FName Id : PreparedSaveData.Completed)
	{
		Completed.Add(Id);
	}
	if (ObjectiveTable)
	{
		ReconcileTable();
	}
	else
	{
		OnObjectivesChanged.Broadcast();
	}
}

void UTerObjectiveTrackerComponent::DiscardPreparedSaveData()
{
	PreparedSaveData = FTerObjectiveSaveData();
	bHasPreparedSaveData = false;
}
