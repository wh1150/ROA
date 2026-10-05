#pragma once

#include "CoreMinimal.h"
#include "TerDialogueCompiler.h"

/** Path editing never moves or deletes source files or Unreal packages. */
namespace TerDialoguePathSettings
{
	bool ValidateRelocation(const FTerDialogueRule& Before, const FTerDialogueRule& After, FString& OutError);
	/** Versionable inventory survives removal of the previous source directory. */
	bool CheckInventory(const FTerDialogueRuleSet& Rules, const FString& RuleSetPath, bool bRecord, FString& OutError);
	/** Explicit authoring deletion removes only this source from the missing-file inventory. */
	bool ForgetSource(const FTerDialogueRule& Rule, const FString& SourcePath, const FString& RuleSetPath, FString& OutError);
	void Open(const FString& RuleSetPath,
		TFunction<bool(const FString&, FString&)> PrepareWrite, TFunction<void()> OnApplied);
}
