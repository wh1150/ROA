#pragma once

#include "CoreMinimal.h"
#include "NKMLocalizationTypes.h"
#include "NKMTextIdentityMigration.h"
#include "UObject/StrongObjectPtr.h"

class UWidgetBlueprint;
class FTextProperty;

struct FNKMUITextMigrationEntry
{
	UWidgetBlueprint* Blueprint = nullptr;
	UObject* Owner = nullptr;
	TWeakObjectPtr<UObject> OwnerSnapshot;
	FName PropertyName;
	FTextProperty* Property = nullptr;
	FText Original;
	FString Key;
	FString Source;
	FString OriginalVariableDefault;
	bool bBlueprintVariable = false;
};

struct FNKMUITextMigrationPlan
{
	TArray<TStrongObjectPtr<UWidgetBlueprint>> Blueprints;
	TArray<FNKMUITextMigrationEntry> Entries;
	TArray<FNKMLocalizationFileChange> FileChanges;
	FNKMLocalizationDocument Document;
	FString JsonPath;
	FString TableId;
	FString TableAssetPath;
	TArray<FString> Skipped;
	FString Summary;
	bool bStandaloneTable = false;
};

/** Editor-only migration of authored WidgetTree FText and user-declared FText defaults. */
class NKMLOCALIZATIONEDITOR_API FNKMUITextMigration
{
public:
	static bool Scan(const FString& AssetRoot, const FString& JsonPath, const FString& TableId,
		const FString& TableAssetPath, FNKMUITextMigrationPlan& Plan, FString& Error);
	static bool Apply(FNKMUITextMigrationPlan& Plan, FString& BackupRoot, FString& Error);
};
