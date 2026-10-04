#pragma once

#include "CoreMinimal.h"

struct FNKMTextIdentityRedirect
{
	FString FromNamespace;
	FString FromKey;
	FString ToNamespace;
	FString ToKey;
	FString Source;
};

struct FNKMLocalizationFileChange
{
	FString Path;
	FString Original;
	FString Updated;
	bool bDelete = false;
	bool bMustBeMissing = false;
};

/** Plans translation-preserving identity copies; never discards the old identity. */
class NKMLOCALIZATIONEDITOR_API FNKMTextIdentityMigration
{
public:
	static bool Plan(const FString& TargetRoot, const TArray<FNKMTextIdentityRedirect>& Redirects,
		TArray<FNKMLocalizationFileChange>& Changes, FString& Error);
	/** Checks all snapshots and backups before writing; rolls back on a write failure. */
	static bool Apply(const TArray<FNKMLocalizationFileChange>& Changes, FString& BackupRoot, FString& Error);
};
