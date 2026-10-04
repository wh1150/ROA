#pragma once

#include "CoreMinimal.h"
#include "TerDialogueCompiler.h"

/** Merges compiled dialogue text into the project localization source and its String Table asset. */
class TERDIALOGUEEDITOR_API FTerDialogueLocalizationAdapter
{
public:
	static bool Sync(
		const FTerDialogueRuleSet& RuleSet,
		const TArray<FTerDialogueCompileOutput>& CompileOutputs,
		bool bSyncStringTableAssets,
		FString& OutError,
		FNKMLocalizationPublishTransaction* Transaction = nullptr);
};
