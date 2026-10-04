#pragma once

#include "CoreMinimal.h"
#include "NKMLocalizationTypes.h"

class ULocalizationTarget;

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
	/** Reads managed Target reports from the Ter root; other targets keep Unreal's behavior. */
	static void RefreshTargetStatus(ULocalizationTarget& Target);
	static bool EnsureTarget(
		FNKMLocalizationResult& OutResult,
		FNKMLocalizationTargetSyncReport* OutReport = nullptr,
		bool bGenerateConfigs = false);
};
