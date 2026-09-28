#pragma once

#include "CoreMinimal.h"
#include "NKMDialogueCompiler.h"

/** Merges compiled dialogue text into the project localization source and its String Table asset. */
class NKMDIALOGUEEDITOR_API FNKMDialogueLocalizationAdapter
{
public:
	static bool Sync(
		const FNKMDialogueRuleSet& RuleSet,
		const TArray<FNKMDialogueCompileOutput>& CompileOutputs,
		bool bSyncStringTableAssets,
		FString& OutError);
};
