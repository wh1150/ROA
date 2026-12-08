#include "World/Progress/TerGlobalWorldProgressSubsystem.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Save/TerSaveSectionSerialization.h"
#include "Save/TerSaveGameSubsystem.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "TerLogChannels.h"

bool UTerGlobalWorldProgressSubsystem::ReadLastRestFromSlot(const FString& SlotName,
	FTerWorldProgressRestPoint& OutRestPoint) const
{
	OutRestPoint =
	{
	};
	FTerGlobalWorldProgressSaveData Data;
	if (!ReadSaveDataFromSlot(SlotName, Data) || !Data.LastRest.Id.IsValid() || Data.LastRest.MapPackage.IsEmpty())
	{
		return false;
	}
	OutRestPoint = Data.LastRest;
	return true;
}

bool UTerGlobalWorldProgressSubsystem::ReadCurrentMapFromSlot(const FString& SlotName, FString& OutMapPackage) const
{
	OutMapPackage.Reset();
	FTerGlobalWorldProgressSaveData Data;
	if (!ReadSaveDataFromSlot(SlotName, Data) || Data.CurrentMap.IsEmpty())
	{
		return false;
	}
	OutMapPackage = Data.CurrentMap;
	return true;
}

bool UTerGlobalWorldProgressSubsystem::ReadSaveDataFromSlot(const FString& SlotName,
	FTerGlobalWorldProgressSaveData& OutData) const
{
	const UTerSaveGameSubsystem* Save = SaveSubsystem.Get();
	FString Json;
	int32 Version = 0;
	if (!Save || !Save->ReadSlotSection(SlotName, GetSaveCategory(), GetSaveSectionName(), Json, Version))
	{
		return false;
	}

	FString Error;
	while (Version < GetSaveSectionVersion())
	{
		// Migration transforms only this local JSON; no session or prepared snapshot is changed.
		if (!const_cast<UTerGlobalWorldProgressSubsystem*>(this)->MigrateSaveData(Version, Json, Error))
		{
			return false;
		}
		++Version;
	}
	return Version == GetSaveSectionVersion()
		&& FTerSaveSectionSerialization::JsonToStruct(Json, FTerGlobalWorldProgressSaveData::StaticStruct(), &OutData, Error);
}

bool UTerGlobalWorldProgressSubsystem::MigrateSaveData(const int32 FromVersion, FString& InOutDataJson, FString& OutError)
{
	if (FromVersion == 3)
	{
		// v4 adds the transition destination; older saves resume at their last rest's map.
		TSharedPtr<FJsonObject> Data;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(InOutDataJson);
		if (!FJsonSerializer::Deserialize(Reader, Data) || !Data.IsValid())
		{
			OutError = TEXT("World.Progress v3 is not a valid JSON object.");
			return false;
		}
		Data->SetStringField(TEXT("currentMap"), FString());
		FString MigratedJson;
		const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&MigratedJson);
		if (!FJsonSerializer::Serialize(Data.ToSharedRef(), Writer))
		{
			OutError = TEXT("World.Progress v3 migration could not write the upgraded section.");
			return false;
		}
		InOutDataJson = MoveTemp(MigratedJson);
		return true;
	}

	if (FromVersion == 2)
	{
		TSharedPtr<FJsonObject> Data;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(InOutDataJson);
		const TSharedPtr<FJsonObject>* Maps = nullptr;
		if (!FJsonSerializer::Deserialize(Reader, Data) || !Data.IsValid()
			|| !Data->TryGetObjectField(TEXT("Maps"), Maps) || !Maps || !Maps->IsValid())
		{
			OutError = TEXT("World.Progress v2 has invalid map data.");
			return false;
		}

		for (const auto& Map : (*Maps)->Values)
		{
			const TSharedPtr<FJsonObject>* MapData = nullptr;
			if (!Map.Value.IsValid() || !Map.Value->TryGetObject(MapData) || !MapData || !MapData->IsValid())
			{
				OutError = TEXT("World.Progress v2 contains an invalid map record.");
				return false;
			}
			(*MapData)->SetObjectField(TEXT("dropCounts"), MakeShared<FJsonObject>());
		}

		FString MigratedJson;
		const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&MigratedJson);
		if (!FJsonSerializer::Serialize(Data.ToSharedRef(), Writer))
		{
			OutError = TEXT("World.Progress v2 migration could not write the upgraded section.");
			return false;
		}
		InOutDataJson = MoveTemp(MigratedJson);
		return true;
	}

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
	for (const auto& DropMap : DropCountsByMap)
	{
		if (!CompletedByMap.Contains(DropMap.Key))
		{
			MapNames.Add(DropMap.Key);
		}
	}
	MapNames.Sort();
	for (const FString& Map : MapNames)
	{
		FTerWorldProgressMapSaveData& MapData = Data.Maps.Add(Map);
		if (const TMap<FString, int32>* Counts = DropCountsByMap.Find(Map))
		{
			MapData.DropCounts = *Counts;
			MapData.DropCounts.KeySort(TLess<FString>());
		}

		const TSet<FTerWorldProgressKey>* Completed = CompletedByMap.Find(Map);
		if (!Completed)
		{
			continue;
		}

		struct FSortableCompletion
		{
			FTerWorldProgressKey Key;
			FString Kind;
			FString Id;
		};
		TArray<FSortableCompletion> Completions;
		Completions.Reserve(Completed->Num());
		for (const FTerWorldProgressKey& Key : *Completed)
		{
			FSortableCompletion& Completion = Completions.AddDefaulted_GetRef();
			Completion.Key = Key;
			Completion.Kind = Key.Kind.ToString();
			Completion.Id = Key.Id.ToString();
		}
		Completions.Sort([](const FSortableCompletion& A, const FSortableCompletion& B)
		{
			if (A.Key.Kind != B.Key.Kind)
			{
				return A.Kind < B.Kind;
			}
			return A.Id < B.Id;
		});
		MapData.Completed.Reserve(Completions.Num());
		for (const FSortableCompletion& Completion : Completions)
		{
			MapData.Completed.Add(Completion.Key);
		}
	}
	Data.LastRest = LastRest;
	Data.CurrentMap = CurrentMap;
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
	DropCountsByMap.Reset();
	++DropSnapshotGeneration;
	for (auto& Map : PreparedData->Maps)
	{
		TSet<FTerWorldProgressKey>& Completed = CompletedByMap.Add(Map.Key);
		for (const FTerWorldProgressKey& Key : Map.Value.Completed) Completed.Add(Key);
		if (!Map.Value.DropCounts.IsEmpty())
		{
			DropCountsByMap.Add(Map.Key, MoveTemp(Map.Value.DropCounts));
		}
	}
	LastRest = PreparedData->LastRest;
	CurrentMap = PreparedData->CurrentMap;
	// Notify only after the save subsystem has applied every section.
}

void UTerGlobalWorldProgressSubsystem::DiscardPreparedSaveData()
{
	PreparedData.Reset();
}
