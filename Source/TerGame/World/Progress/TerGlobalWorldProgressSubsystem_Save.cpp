#include "World/Progress/TerGlobalWorldProgressSubsystem.h"

#include "Save/TerSaveSectionSerialization.h"
#include "TerLogChannels.h"

bool UTerGlobalWorldProgressSubsystem::MigrateSaveData(const int32 FromVersion, FString& InOutDataJson, FString& OutError)
{
	if (FromVersion != 1)
	{
		OutError = FString::Printf(TEXT("World.Progress cannot migrate version %d."), FromVersion);
		return false;
	}
	UE_LOG(LogTer, Warning, TEXT("World.Progress v1 has no map identity; discarding its development progress and last rest for v2."));
	const FTerGlobalWorldProgressSaveData Empty;
	return FTerSaveSectionSerialization::StructToJson(FTerGlobalWorldProgressSaveData::StaticStruct(), &Empty, InOutDataJson, OutError);
}

bool UTerGlobalWorldProgressSubsystem::CaptureSaveData(FString& OutDataJson, FString& OutError) const
{
	if (!IsProgressReady())
	{
		OutError = TEXT("Global world progress is not ready.");
		return false;
	}
	FTerGlobalWorldProgressSaveData Data;
	TArray<FString> MapNames;
	CompletedByMap.GetKeys(MapNames);
	MapNames.Sort();
	for (const FString& Map : MapNames)
	{
		FTerWorldProgressMapSaveData& MapData = Data.Maps.Add(Map);
		MapData.Completed = CompletedByMap.FindChecked(Map).Array();
		MapData.Completed.Sort([](const FTerWorldProgressKey& A, const FTerWorldProgressKey& B)
		{
			if (A.Kind != B.Kind) return A.Kind.ToString() < B.Kind.ToString();
			return A.Id.ToString() < B.Id.ToString();
		});
	}
	Data.LastRest = LastRest;
	return FTerSaveSectionSerialization::StructToJson(FTerGlobalWorldProgressSaveData::StaticStruct(), &Data, OutDataJson, OutError);
}

bool UTerGlobalWorldProgressSubsystem::CollectSaveAssets(const FString& DataJson, const bool bResetToDefault,
	const FTerSaveAssetCollectionContext& Context, FTerSaveAssetRequests& OutRequests, FString& OutError) const
{
	return true;
}

bool UTerGlobalWorldProgressSubsystem::PrepareSaveData(const FString& DataJson, const bool bResetToDefault, FString& OutError)
{
	PreparedData.Reset();
	FTerGlobalWorldProgressSaveData Data;
	if (!bResetToDefault && !FTerSaveSectionSerialization::JsonToStruct(
		DataJson, FTerGlobalWorldProgressSaveData::StaticStruct(), &Data, OutError)) return false;
	for (auto It = Data.Maps.CreateIterator(); It; ++It)
	{
		if (It.Key().IsEmpty())
		{
			UE_LOG(LogTer, Warning, TEXT("World.Progress skipped records with an empty map key."));
			It.RemoveCurrent();
			continue;
		}
		TSet<FTerWorldProgressKey> Unique;
		for (const FTerWorldProgressKey& Key : It.Value().Completed)
		{
			if (!Key.IsValid())
			{
				UE_LOG(LogTer, Warning, TEXT("World.Progress skipped invalid completion key (Map='%s', Kind='%s', Id='%s')."),
					*It.Key(), *Key.Kind.ToString(), *Key.Id.ToString());
				continue;
			}
			Unique.Add(Key);
		}
		It.Value().Completed = Unique.Array();
	}
	if (Data.LastRest.MapPackage.IsEmpty() != !Data.LastRest.Id.IsValid())
	{
		UE_LOG(LogTer, Warning, TEXT("World.Progress skipped an incomplete last-rest map/ID pair."));
		Data.LastRest = {};
	}
	PreparedData = MoveTemp(Data);
	return true;
}

bool UTerGlobalWorldProgressSubsystem::ValidatePreparedSaveData(FString& OutError) const
{
	if (PreparedData.IsSet()) return true;
	OutError = TEXT("Global world progress has no prepared snapshot.");
	return false;
}

void UTerGlobalWorldProgressSubsystem::ApplyPreparedSaveData()
{
	check(PreparedData.IsSet());
	CompletedByMap.Reset();
	for (const auto& Map : PreparedData->Maps)
	{
		TSet<FTerWorldProgressKey>& Completed = CompletedByMap.Add(Map.Key);
		for (const FTerWorldProgressKey& Key : Map.Value.Completed) Completed.Add(Key);
	}
	LastRest = PreparedData->LastRest;
	// Notify only after the save subsystem has applied every section.
}

void UTerGlobalWorldProgressSubsystem::DiscardPreparedSaveData()
{
	PreparedData.Reset();
}
