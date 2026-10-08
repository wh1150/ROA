#include "TerDialogueSourceBrowser.h"
#include "TerDialogueProjectPaths.h"
#include "TerDialogueGraphEditorTypes.h"
#include "EdGraph/EdGraphPin.h"

namespace TerDialogueSourceBrowser
{
	void BuildTree(const TArray<TSharedPtr<FTerDialogueSourceItem>>& Sources, const FTerDialogueRuleSet& Rules,
		const FString& Query, TArray<TSharedPtr<FTerDialogueSourceItem>>& OutRoots)
	{
		OutRoots.Reset();
		TArray<FString> Terms; Query.ParseIntoArrayWS(Terms);
		TMap<FString, TSharedPtr<FTerDialogueSourceItem>> Folders;
		for (const auto& Source : Sources)
		{
			if (!Source || !Rules.Rules.IsValidIndex(Source->RuleIndex)) { continue; }
			const auto& Rule = Rules.Rules[Source->RuleIndex];
			const FString Root = TerDialogueProjectPaths::Resolve(Rule.SourceRoot);
			FString Relative = TerDialogueProjectPaths::Resolve(Source->Path);
			if (!FPaths::IsUnderDirectory(Relative, Root)) { continue; }
			FPaths::MakePathRelativeTo(Relative, *(Root + TEXT("/")));
			const FString SearchText = Rule.Id.ToString() + TEXT("/") + Relative;
			if (Terms.ContainsByPredicate([&SearchText](const FString& Term) { return !SearchText.Contains(Term, ESearchCase::IgnoreCase); })) { continue; }
			const FString RootKey = FString::Printf(TEXT("%d:%s"), Source->RuleIndex, *Root);
			auto MakeFolder = [&](const FString& Key, const FString& Path, const FString& Label)
			{
				auto Folder = MakeShared<FTerDialogueSourceItem>(); Folder->bFolder = true;
				Folder->Key = Key; Folder->Path = Path; Folder->Label = Label; Folder->RuleIndex = Source->RuleIndex;
				Folders.Add(Key, Folder); return Folder;
			};
			auto Parent = Folders.FindRef(RootKey);
			if (!Parent) { Parent = MakeFolder(RootKey, Root, Rule.Id.ToString()); OutRoots.Add(Parent); }
			TArray<FString> Segments; Relative.ParseIntoArray(Segments, TEXT("/"), true);
			FString FolderPath = Root, FolderKey = RootKey;
			for (int32 Index = 0; Index + 1 < Segments.Num(); ++Index)
			{
				FolderPath /= Segments[Index]; FolderKey += TEXT("/") + Segments[Index];
				auto Folder = Folders.FindRef(FolderKey);
				if (!Folder) { Folder = MakeFolder(FolderKey, FolderPath, Segments[Index]); Parent->Children.Add(Folder); }
				Parent = Folder;
			}
			Source->Label = FPaths::GetCleanFilename(Source->Path); Source->Key = RootKey + TEXT("/") + Relative;
			Parent->Children.Add(Source);
		}
		TFunction<void(TArray<TSharedPtr<FTerDialogueSourceItem>>&)> Sort = [&](auto& Items)
		{
			Items.Sort([](const auto& A, const auto& B) { return A->bFolder != B->bFolder ? A->bFolder : A->Label < B->Label; });
			for (auto& Item : Items) { if (Item->bFolder) { Sort(Item->Children); } }
		};
		Sort(OutRoots);
	}

	TSharedPtr<FTerDialogueSourceItem> FindGeneratedSource(const TArray<TSharedPtr<FTerDialogueSourceItem>>& Sources,
		const FTerDialogueRuleSet& Rules, const FString& GeneratedPath, FName GeneratedRuleId)
	{
		if (GeneratedPath.IsEmpty() || GeneratedRuleId.IsNone()) { return nullptr; }
		TSharedPtr<FTerDialogueSourceItem> Match;
		for (const auto& Source : Sources)
		{
			if (Source && Rules.Rules.IsValidIndex(Source->RuleIndex) && Rules.Rules[Source->RuleIndex].Id == GeneratedRuleId
				&& FPaths::IsSamePath(TerDialogueProjectPaths::Resolve(Source->Path), TerDialogueProjectPaths::Resolve(GeneratedPath)))
			{ if (Match) { return nullptr; } Match = Source; }
		}
		return Match;
	}

	void GetJumpTargets(const UTerDialogueEdGraphNode* Jump, TArray<TSharedPtr<FString>>& OutIds)
	{
		OutIds.Reset();
		if (!Jump || Jump->NodeType != ETerDialogueNodeType::Jump || !Jump->GetGraph()) { return; }
		TMap<FName, int32> Counts;
		for (UEdGraphNode* Object : Jump->GetGraph()->Nodes)
		{ if (auto* Node = Cast<UTerDialogueEdGraphNode>(Object); Node && Node != Jump && Node->GetInputPin() && !Node->NodeId.IsNone()) { ++Counts.FindOrAdd(Node->NodeId); } }
		for (const auto& Pair : Counts) { if (Pair.Value == 1) { OutIds.Add(MakeShared<FString>(Pair.Key.ToString())); } }
		OutIds.Sort([](const auto& A, const auto& B) { return *A < *B; });
	}
	bool ConnectJump(UTerDialogueEdGraphNode* Jump, FName TargetId)
	{
		if (!Jump || Jump->NodeType != ETerDialogueNodeType::Jump || !Jump->GetGraph()) { return false; }
		UTerDialogueEdGraphNode* Target = nullptr;
		for (UEdGraphNode* Object : Jump->GetGraph()->Nodes)
		{
			auto* Node = Cast<UTerDialogueEdGraphNode>(Object);
			if (Node && Node != Jump && Node->NodeId == TargetId && Node->GetInputPin()) { if (Target) { return false; } Target = Node; }
		}
		auto* Output = Jump->GetOutputPin(UTerDialogueEdGraphNode::TargetPinName);
		if (!Target || !Output || !Jump->GetSchema()) { return false; }
		Jump->GetGraph()->Modify(); Jump->Modify(); Target->Modify(); Output->Modify(); Target->GetInputPin()->Modify();
		for (auto* Previous : Output->LinkedTo) { Previous->Modify(); Previous->GetOwningNode()->Modify(); }
		return Jump->GetSchema()->TryCreateConnection(Output, Target->GetInputPin());
	}
}
