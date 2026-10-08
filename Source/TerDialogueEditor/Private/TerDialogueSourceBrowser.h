#pragma once
#include "CoreMinimal.h"
#include "TerDialogueCompiler.h"

class UTerDialogueEdGraphNode;
struct FTerDialogueSourceItem
{
	FString Path;
	int32 RuleIndex = INDEX_NONE;
	FString Label;
	FString Key;
	bool bFolder = false;
	TArray<TSharedPtr<FTerDialogueSourceItem>> Children;
};

namespace TerDialogueSourceBrowser
{
	void BuildTree(const TArray<TSharedPtr<FTerDialogueSourceItem>>& Sources, const FTerDialogueRuleSet& Rules,
		const FString& Query, TArray<TSharedPtr<FTerDialogueSourceItem>>& OutRoots);
	TSharedPtr<FTerDialogueSourceItem> FindGeneratedSource(const TArray<TSharedPtr<FTerDialogueSourceItem>>& Sources,
		const FTerDialogueRuleSet& Rules, const FString& GeneratedPath, FName GeneratedRuleId);
	void GetJumpTargets(const UTerDialogueEdGraphNode* Jump, TArray<TSharedPtr<FString>>& OutIds);
	bool ConnectJump(UTerDialogueEdGraphNode* Jump, FName TargetId);
}
