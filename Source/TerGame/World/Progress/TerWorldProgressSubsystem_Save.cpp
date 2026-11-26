#include "World/Progress/TerWorldProgressSubsystem.h"

#include "World/Progress/TerGlobalWorldProgressSubsystem.h"

namespace TerWorldProgressSubsystem_SavePrivate
{
	FString MakeDropKey(FGuid SpawnerId, const FPrimaryAssetId& ItemId)
	{
		return SpawnerId.ToString(EGuidFormats::Digits) + TEXT("|") + ItemId.ToString().ToLower();
	}
}

int32 UTerWorldProgressSubsystem::GetDropCount(FGuid SpawnerId, const FPrimaryAssetId& ItemId) const
{
	return GetGlobalProgress()->GetDropCount(GetCurrentMapPackage(),
		TerWorldProgressSubsystem_SavePrivate::MakeDropKey(SpawnerId, ItemId));
}

uint64 UTerWorldProgressSubsystem::GetDropSnapshotGeneration() const
{
	const UTerGlobalWorldProgressSubsystem* Progress = GetGlobalProgress();
	return Progress ? Progress->DropSnapshotGeneration : 0;
}

void UTerWorldProgressSubsystem::RecordDrop(FGuid SpawnerId, const FPrimaryAssetId& ItemId, uint64 DropSnapshotGeneration)
{
	if (CanChangeProgress() && DropSnapshotGeneration == GetDropSnapshotGeneration())
	{
		GetGlobalProgress()->RecordDrop(GetCurrentMapPackage(),
			TerWorldProgressSubsystem_SavePrivate::MakeDropKey(SpawnerId, ItemId));
	}
}

bool UTerWorldProgressSubsystem::CaptureSaveData(FString& OutDataJson, FString& OutError) const
{
	if (!IsProgressReady())
	{
		OutError = TEXT("World progress is not ready.");
		return false;
	}
	return GetGlobalProgress()->CaptureSaveData(OutDataJson, OutError);
}
