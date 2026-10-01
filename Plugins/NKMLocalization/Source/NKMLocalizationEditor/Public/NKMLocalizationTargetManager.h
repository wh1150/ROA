#pragma once

#include "CoreMinimal.h"
#include "NKMLocalizationTypes.h"

struct FNKMLocalizationTargetSyncReport
{
	FString TargetName;
	bool bCreated = false;
	bool bUpdated = false;
	TArray<FString> ConfigPaths;
};

/** Creates and synchronizes the Unreal Localization Dashboard target owned by NKM Localization. */
class NKMLOCALIZATIONEDITOR_API FNKMLocalizationTargetManager
{
public:
	static bool EnsureTarget(
		FNKMLocalizationResult& OutResult,
		FNKMLocalizationTargetSyncReport* OutReport = nullptr);
};
