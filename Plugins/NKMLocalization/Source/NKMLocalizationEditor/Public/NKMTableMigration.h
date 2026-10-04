#pragma once

#include "CoreMinimal.h"
#include "NKMLocalizationSettings.h"
#include "NKMLocalizationTypes.h"
#include "NKMTextIdentityMigration.h"

class UStringTable;

/** A frozen, explicitly confirmed migration of one existing String Table. */
struct FNKMTableMigrationPlan
{
	TWeakObjectPtr<UStringTable> Asset;
	FNKMLocalizationTable OriginalTable, DesiredTable;
	TMap<FName, FString> OriginalMetadata;
	TArray<FNKMLocalizationFileChange> Files;
	TArray<FNKMTextBindingProfile> Profiles;
	FString SettingsSnapshot, AssetDigest, Summary;
	bool bReady = false;
};

class NKMLOCALIZATIONEDITOR_API FNKMTableMigration
{
public:
	static bool PlanOwnership(const FString& Package, bool bGenerated, const FString& SourceRelative,
		FNKMTableMigrationPlan& Plan, FNKMLocalizationResult& Result);
	static bool PlanKeys(FName ProfileName, const FString& KeyPattern, bool bEncodeIds,
		FNKMTableMigrationPlan& Plan, FNKMLocalizationResult& Result);
	static bool Apply(FNKMTableMigrationPlan& Plan, FString& BackupRoot, FNKMLocalizationResult& Result);
#if WITH_DEV_AUTOMATION_TESTS
	static bool ApplyWithSyncForTesting(FNKMTableMigrationPlan& Plan, FString& BackupRoot, FNKMLocalizationResult& Result,
		TFunctionRef<bool(const FNKMLocalizationDocument&, FNKMLocalizationResult&)> Sync);
#endif
private:
	static bool ApplyInternal(FNKMTableMigrationPlan& Plan, FString& BackupRoot, FNKMLocalizationResult& Result,
		TFunctionRef<bool(const FNKMLocalizationDocument&, FNKMLocalizationResult&)> Sync);
};
