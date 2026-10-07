#pragma once

#include "CoreMinimal.h"
#include "TerDialogueCompiler.h"

class FNKMLocalizationPublishTransaction;

struct FTerDialogueMigrationSource
{
	FString Path, AssetPath, BeforeHash, UpgradedJson;
	FName DialogueId;
	int32 RuleIndex = INDEX_NONE;
	int32 BeforeVersion = 0;
};

/** Schema-only migration: never renames IDs, rewrites tags or infers missing originals. */
namespace TerDialogueMigration
{
	bool UpgradeSource(const FString& Json, const FTerDialogueRule& Rule, FString& Upgraded, int32& BeforeVersion, FString& Error);
	bool Plan(const FTerDialogueRuleSet& Rules, TArray<FTerDialogueMigrationSource>& Sources, FString& Error);
	bool Apply(const TArray<FTerDialogueMigrationSource>& Sources, FNKMLocalizationPublishTransaction& Publication, FString& Error);
}
