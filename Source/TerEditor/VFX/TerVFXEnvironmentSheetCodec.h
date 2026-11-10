#pragma once

#include "Engine/Scene.h"
#include "TerVFXEnvironmentPreview.h"
#include "UObject/StrongObjectPtr.h"

class UDataAsset;
class UTerVFXEnvironmentProfile;

namespace TerVFXEnvironmentSheet
{
	constexpr int32 SchemaVersion = 1;
	constexpr int32 MaxSnapshotCharacters = 524288;

	/** Fully decoded and checked before any persistent object is modified. */
	struct FPreparedSnapshot
	{
		TStrongObjectPtr<UDataAsset> Sky;
		TStrongObjectPtr<UDataAsset> Weather;
		FPostProcessSettings PostProcess;
		bool bEnabled = false;
		float Priority = 0;
		float Weight = 1;
		bool bApplySky = true;
		bool bApplyWeather = true;
		bool bApplyLocalPostProcess = true;
		bool bApplyKeyLight = false;
		FTerVFXKeyLightSettings KeyLight;
	};

	bool ExportSnapshot(const UTerVFXEnvironmentProfile* Profile, FString& OutJson, FString& Error);
	bool PrepareSnapshot(const UTerVFXEnvironmentProfile* Profile, const FString& Json, FPreparedSnapshot& Out, FString& Error);
	bool CommitSnapshot(UTerVFXEnvironmentProfile* Profile, FPreparedSnapshot& Snapshot, int32 Revision, const FString& UpdatedAt, FString& Error);
	bool CommitCapturedSnapshot(UTerVFXEnvironmentProfile* Profile, FPreparedSnapshot& Snapshot, FString& Error);
	/** Receives into a selected profile, or creates/reuses the canonical profile for Id after validation. */
	bool ImportFetchedSnapshot(UTerVFXEnvironmentProfile* SelectedProfile, const FString& Id, const FString& Json,
		int32 Revision, const FString& UpdatedAt, UTerVFXEnvironmentProfile*& OutProfile, FString& Error);
}
