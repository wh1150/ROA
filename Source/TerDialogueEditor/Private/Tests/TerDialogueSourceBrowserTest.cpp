#if WITH_DEV_AUTOMATION_TESTS
#include "TerDialogueSourceBrowser.h"
#include "TerDialogueProjectPaths.h"
#include "TerDialogueGraphEditorTypes.h"
#include "EdGraph/EdGraphPin.h"
#include "Misc/AutomationTest.h"
#include "Editor.h"
#include "ScopedTransaction.h"
#include "Widgets/Input/SSearchableComboBox.h"
#include "Widgets/Text/STextBlock.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDialogueSourceTreeTest, "Ter.Dialogue.Editor.SourceTreeAndSearch",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerDialogueSourceTreeTest::RunTest(const FString&)
{
	FTerDialogueRuleSet Rules;
	FTerDialogueRule Rule; Rule.Id = TEXT("Story"); Rule.SourceRoot = TEXT("Content/Ter/Dialogue/Source"); Rules.Rules.Add(Rule);
	Rule.Id = TEXT("Cinematics"); Rules.Rules.Add(Rule);
	TArray<TSharedPtr<FTerDialogueSourceItem>> Sources;
	auto Add = [&](FString Relative, int32 RuleIndex)
	{
		auto Item = MakeShared<FTerDialogueSourceItem>(); Item->Path = TerDialogueProjectPaths::Resolve(Rules.Rules[RuleIndex].SourceRoot / Relative);
		Item->RuleIndex = RuleIndex; Sources.Add(Item); return Item;
	};
	auto Intro = Add(TEXT("Chapter01/Intro.dialogue.json"), 0);
	Add(TEXT("Chapter02/Intro.dialogue.json"), 0); Add(TEXT("Top.dialogue.json"), 0);
	Add(TEXT("Scene/Intro.dialogue.json"), 1);
	TArray<TSharedPtr<FTerDialogueSourceItem>> Roots;
	TerDialogueSourceBrowser::BuildTree(Sources, Rules, TEXT(""), Roots);
	TestEqual(TEXT("Rules are separate roots even when they share a directory"), Roots.Num(), 2);
	const auto* Story = Roots.FindByPredicate([](const auto& Item) { return Item->Label == TEXT("Story"); });
	if (TestNotNull(TEXT("Story root exists"), Story))
	{
		TestEqual(TEXT("Two chapters and a root file"), (*Story)->Children.Num(), 3);
		TestTrue(TEXT("Folders sort before files"), (*Story)->Children[0]->bFolder);
		TestEqual(TEXT("Relative folder name is displayed"), (*Story)->Children[0]->Label, FString(TEXT("Chapter01")));
		TestTrue(TEXT("Tree leaf reuses registered source identity"), (*Story)->Children[0]->Children[0] == Intro);
		TestEqual(TEXT("File label contains only filename"), Intro->Label, FString(TEXT("Intro.dialogue.json")));
	}
	TerDialogueSourceBrowser::BuildTree(Sources, Rules, TEXT("chapter01 INTRO"), Roots);
	TestEqual(TEXT("Search is case insensitive and all terms must match"), Roots.Num(), 1);
	if (!Roots.IsEmpty()) TestEqual(TEXT("Only matching folder remains"), Roots[0]->Children.Num(), 1);
	TerDialogueSourceBrowser::BuildTree(Sources, Rules, TEXT("not-present"), Roots);
	TestTrue(TEXT("No-match search returns an empty tree"), Roots.IsEmpty());
	TestEqual(TEXT("Filtering does not remove compilation sources"), Sources.Num(), 4);
	TestTrue(TEXT("Generated metadata resolves exact registered source and rule"), TerDialogueSourceBrowser::FindGeneratedSource(Sources, Rules, Intro->Path, TEXT("Story")) == Intro);
	TestFalse(TEXT("Wrong rule does not guess by file name"), TerDialogueSourceBrowser::FindGeneratedSource(Sources, Rules, Intro->Path, TEXT("Cinematics")).IsValid());
	TestFalse(TEXT("Unregistered path cannot be opened via generated metadata"), TerDialogueSourceBrowser::FindGeneratedSource(Sources, Rules, TEXT("Content/Missing/Intro.dialogue.json"), TEXT("Story")).IsValid());
	TestFalse(TEXT("Missing metadata cannot silently select a similarly named file"), TerDialogueSourceBrowser::FindGeneratedSource(Sources, Rules, TEXT(""), TEXT("Story")).IsValid());
	Sources.Add(Intro);
	TestFalse(TEXT("Ambiguous inventory is rejected"), TerDialogueSourceBrowser::FindGeneratedSource(Sources, Rules, Intro->Path, TEXT("Story")).IsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDialogueJumpPickerTest, "Ter.Dialogue.Editor.JumpPickerConnectionsAndUndo",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerDialogueJumpPickerTest::RunTest(const FString&)
{
	auto* Graph = NewObject<UTerDialogueEdGraph>(GetTransientPackage(), NAME_None, RF_Transactional);
	Graph->Schema = UTerDialogueEdGraphSchema::StaticClass();
	auto Add = [&](FName Id, ETerDialogueNodeType Type)
	{
		auto* Node = NewObject<UTerDialogueEdGraphNode>(Graph, NAME_None, RF_Transactional);
		Node->NodeId = Id; Node->NodeType = Type; Graph->AddNode(Node); Node->AllocateDefaultPins(); return Node;
	};
	auto* Jump = Add(TEXT("Jump"), ETerDialogueNodeType::Jump);
	auto* A = Add(TEXT("A"), ETerDialogueNodeType::End);
	auto* B = Add(TEXT("B"), ETerDialogueNodeType::End);
	Add(TEXT("Entry"), ETerDialogueNodeType::Entry);
	TArray<TSharedPtr<FString>> Ids;
	TerDialogueSourceBrowser::GetJumpTargets(Jump, Ids);
	TestEqual(TEXT("Picker excludes self and nodes without input"), Ids.Num(), 2);
	TestTrue(TEXT("First connection succeeds"), TerDialogueSourceBrowser::ConnectJump(Jump, A->NodeId));
	{
		FScopedTransaction Transaction(FText::FromString(TEXT("Dialogue Jump picker test")));
		TestTrue(TEXT("Dropdown selection replaces the wire"), TerDialogueSourceBrowser::ConnectJump(Jump, B->NodeId));
	}
	auto* Output = Jump->GetOutputPin(UTerDialogueEdGraphNode::TargetPinName);
	TestEqual(TEXT("Exactly one target remains"), Output->LinkedTo.Num(), 1);
	TestTrue(TEXT("Graph pin is the selected target"), Output->LinkedTo.Contains(B->GetInputPin()));
	TestTrue(TEXT("Old target link is removed"), A->GetInputPin()->LinkedTo.IsEmpty());
	GEditor->UndoTransaction();
	TestTrue(TEXT("Undo restores previous jump wire"), Output->LinkedTo.Contains(A->GetInputPin()));
	GEditor->RedoTransaction();
	TestTrue(TEXT("Redo restores chosen target"), Output->LinkedTo.Contains(B->GetInputPin()));
	TestFalse(TEXT("Invalid target cannot clear a valid connection"), TerDialogueSourceBrowser::ConnectJump(Jump, TEXT("Missing")));
	Add(TEXT("B"), ETerDialogueNodeType::End);
	TerDialogueSourceBrowser::GetJumpTargets(Jump, Ids);
	TestEqual(TEXT("Duplicate IDs are not offered"), Ids.Num(), 1);
	TestFalse(TEXT("Ambiguous target cannot be connected"), TerDialogueSourceBrowser::ConnectJump(Jump, TEXT("B")));
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDialogueJumpKeyboardTest, "Ter.Dialogue.Editor.JumpPickerKeyboardCommit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerDialogueJumpKeyboardTest::RunTest(const FString&)
{
	TArray<TSharedPtr<FString>> Ids = {MakeShared<FString>(TEXT("Target"))};
	int32 Commits = 0;
	auto Combo = SNew(SSearchableComboBox).OptionsSource(&Ids).bAlwaysSelectItem(true)
		.OnGenerateWidget_Lambda([](TSharedPtr<FString> Id) { return SNew(STextBlock).Text(FText::FromString(*Id)); })
		.OnSelectionChanged_Lambda([&](TSharedPtr<FString>, ESelectInfo::Type Info)
		{ if (Info != ESelectInfo::OnNavigation && Info != ESelectInfo::Direct) { ++Commits; } });
	Combo->SetSelectedItem(Ids[0], ESelectInfo::OnNavigation);
	TestEqual(TEXT("Keyboard highlight does not edit graph"), Commits, 0);
	Combo->SetSelectedItem(Ids[0], ESelectInfo::OnKeyPress);
	TestEqual(TEXT("Enter commits the highlighted selection"), Commits, 1);
	return true;
}
#endif
