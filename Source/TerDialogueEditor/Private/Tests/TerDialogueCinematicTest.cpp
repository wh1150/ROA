#if WITH_DEV_AUTOMATION_TESTS

#include "Dialogue/TerDialogueScriptDataAsset.h"
#include "Misc/AutomationTest.h"
#include "TerDialogueCompiler.h"
#include "TerDialogueGraphEditorTypes.h"
#include "EdGraph/EdGraphPin.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDialogueParallelPaletteIdentityTest, "Ter.Dialogue.Authoring.PalettePreservesForkAndParallel",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerDialogueParallelPaletteIdentityTest::RunTest(const FString&)
{
	auto* Graph = NewObject<UTerDialogueEdGraph>(); Graph->Schema = UTerDialogueEdGraphSchema::StaticClass();
	FGraphContextMenuBuilder Actions(Graph);
	Graph->GetSchema()->GetGraphContextActions(Actions);
	for (const auto Type : {ETerDialogueNodeType::Fork, ETerDialogueNodeType::Parallel})
	{
		const FString Label = StaticEnum<ETerDialogueNodeType>()->GetDisplayNameTextByValue(static_cast<int64>(Type)).ToString();
		TSharedPtr<FEdGraphSchemaAction> PaletteAction;
		for (int32 Index = 0; Index < Actions.GetNumActions(); ++Index)
		{
			const auto& Action = Actions.GetSchemaAction(Index);
			if (Action->GetMenuDescription().ToString() == Label) { PaletteAction = Action; break; }
		}
		if (Type == ETerDialogueNodeType::Fork)
		{
			TestFalse(TEXT("Legacy Fork is not offered in the palette or context menu"), PaletteAction.IsValid());
			auto* LegacyFork = NewObject<UTerDialogueEdGraphNode>(Graph); LegacyFork->NodeType = Type;
			LegacyFork->AllocateDefaultPins();
			TestNotNull(TEXT("Existing Fork retains lane outputs"), LegacyFork->GetOutputPin(UTerDialogueEdGraphNode::MakeParallelPinName(0)));
			TestNotNull(TEXT("Existing Fork retains its Join/Merge boundary"), LegacyFork->GetOutputPin(TEXT("JoinBoundary")));
			continue;
		}
		if (!TestTrue(*FString::Printf(TEXT("%s palette action exists"), *Label), PaletteAction.IsValid())) { continue; }
		auto* Node = Cast<UTerDialogueEdGraphNode>(PaletteAction->PerformAction(Graph, nullptr, FVector2f::ZeroVector, false));
		if (!TestNotNull(*FString::Printf(TEXT("%s palette action creates a node"), *Label), Node)) { continue; }
		TestEqual(TEXT("Palette preserves the selected node type"), Node->NodeType, Type);
		TestTrue(TEXT("Node title matches the selected palette entry"), Node->GetNodeTitle(ENodeTitleType::FullTitle).ToString().StartsWith(TEXT("PARALLEL - ")));
		TestNotNull(TEXT("Parallel retains lane outputs"), Node->GetOutputPin(UTerDialogueEdGraphNode::MakeParallelPinName(0)));
		TestNotNull(TEXT("Parallel retains the Join/Merge boundary"), Node->GetOutputPin(TEXT("JoinBoundary")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDialogueParallelAuthoringTest, "Ter.Dialogue.Authoring.StructuredParallelSchemaAndPins",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerDialogueParallelAuthoringTest::RunTest(const FString&)
{
	const FString Source = TEXT(R"JSON({"schemaVersion":9,"dialogueId":"ParallelTest","entryNodeId":"Entry","nodes":[
	{"nodeId":"Entry","type":"Entry","next":"Fork"},
	{"nodeId":"Fork","type":"Fork","lanes":["A","B"],"join":"Join"},
	{"nodeId":"A","type":"Delay","seconds":0.1,"next":"Join"},
	{"nodeId":"B","type":"Delay","seconds":0.2,"next":"Join"},
	{"nodeId":"Join","type":"Join","next":"End"},
	{"nodeId":"End","type":"End"}]})JSON");
	FTerDialogueRuleSet Rules; FString Error;
	if (!FTerDialogueCompiler::LoadRuleSet(TEXT("Config/Dialogue/DialogueRules.json"), Rules, Error) || Rules.Rules.IsEmpty()) { AddError(Error); return false; }
	auto* Asset = NewObject<UTerDialogueScriptDataAsset>();
	TArray<FName> Speakers; TArray<FTerDialogueLocalizationSourceRecord> Records;
	auto Parse = [&](const FString& Json) { return FTerDialogueCompiler::ParseSource(Json, Rules.Rules[0], *Asset, Speakers, Records, Error); };
	if (!TestTrue(TEXT("Fork AND graph parses"), Parse(Source))) { AddError(Error); }
	if (!TestTrue(TEXT("Parallel OR graph parses"), Parse(Source.Replace(TEXT("\"type\":\"Fork\""), TEXT("\"type\":\"Parallel\"")).Replace(TEXT("\"type\":\"Join\""), TEXT("\"type\":\"Merge\""))))) { AddError(Error); }
	TestFalse(TEXT("Older schema cannot acquire concurrency silently"), Parse(Source.Replace(TEXT("\"schemaVersion\":9"), TEXT("\"schemaVersion\":8"))));
	TestFalse(TEXT("Duplicate lane entries rejected"), Parse(Source.Replace(TEXT("[\"A\",\"B\"]"), TEXT("[\"A\",\"A\"]"))));
	TestFalse(TEXT("Non-string lane rejected"), Parse(Source.Replace(TEXT("[\"A\",\"B\"]"), TEXT("[1,\"B\"]"))));
	TestFalse(TEXT("Early End rejected"), Parse(Source.Replace(TEXT("\"seconds\":0.1,\"next\":\"Join\""), TEXT("\"seconds\":0.1,\"next\":\"End\""))));
	TestFalse(TEXT("Cross-lane link rejected"), Parse(Source.Replace(TEXT("\"seconds\":0.1,\"next\":\"Join\""), TEXT("\"seconds\":0.1,\"next\":\"B\""))));
	TestFalse(TEXT("Cycle rejected"), Parse(Source.Replace(TEXT("\"seconds\":0.1,\"next\":\"Join\""), TEXT("\"seconds\":0.1,\"next\":\"A\""))));
	TestFalse(TEXT("Orphan barrier rejected"), Parse(Source.Replace(TEXT("\"next\":\"Fork\""), TEXT("\"next\":\"Join\""))));
	TestFalse(TEXT("UI visibility in lane rejected"), Parse(Source.Replace(TEXT("\"type\":\"Delay\",\"seconds\":0.1"), TEXT("\"type\":\"SetUIVisibility\",\"visible\":true"))));
	auto* Graph = NewObject<UTerDialogueEdGraph>(); Graph->Schema = UTerDialogueEdGraphSchema::StaticClass();
	auto* Node = NewObject<UTerDialogueEdGraphNode>(Graph); Node->NodeType = ETerDialogueNodeType::Parallel;
	Node->AllocateDefaultPins();
	TestNotNull(TEXT("Parallel lane one"), Node->GetOutputPin(UTerDialogueEdGraphNode::MakeParallelPinName(0)));
	TestNotNull(TEXT("Parallel configuration boundary"), Node->GetOutputPin(TEXT("JoinBoundary")));
	Node->ParallelLaneCount = 3; Node->ReconstructNode();
	TestNotNull(TEXT("Adding lane expands pins"), Node->GetOutputPin(UTerDialogueEdGraphNode::MakeParallelPinName(2)));
	Node->ParallelLaneCount = 2; Node->ReconstructNode();
	TestNull(TEXT("Removing lane shrinks pins"), Node->GetOutputPin(UTerDialogueEdGraphNode::MakeParallelPinName(2)));
	auto* Boundary = NewObject<UTerDialogueEdGraphNode>(Graph); Boundary->NodeType = ETerDialogueNodeType::Join; Boundary->AllocateDefaultPins();
	auto* Delay = NewObject<UTerDialogueEdGraphNode>(Graph); Delay->NodeType = ETerDialogueNodeType::Delay; Delay->AllocateDefaultPins();
	TestFalse(TEXT("Configuration wire rejects non-boundary nodes"), Graph->GetSchema()->TryCreateConnection(Node->GetOutputPin(TEXT("JoinBoundary")), Delay->GetInputPin()));
	TestTrue(TEXT("Configuration wire accepts Join"), Graph->GetSchema()->TryCreateConnection(Node->GetOutputPin(TEXT("JoinBoundary")), Boundary->GetInputPin()));
	auto* Long = NewObject<UTerDialogueScriptDataAsset>(); Long->DialogueId = TEXT("LongLane"); Long->EntryNodeId = TEXT("Entry");
	auto Flow = [](FName Id, ETerDialogueNodeType Type, FName Next = NAME_None) { FTerDialogueNodeData Data; Data.NodeId = Id; Data.Type = Type; Data.NextNodeId = Next; return Data; };
	auto Fork = Flow(TEXT("Fork"), ETerDialogueNodeType::Fork); Fork.ParallelTargets = {TEXT("A0"), TEXT("B")}; Fork.JoinNodeId = TEXT("Join");
	Long->Nodes = {Flow(TEXT("Entry"), ETerDialogueNodeType::Entry, TEXT("Fork")), Fork,
		Flow(TEXT("Join"), ETerDialogueNodeType::Join, TEXT("End")), Flow(TEXT("End"), ETerDialogueNodeType::End), Flow(TEXT("B"), ETerDialogueNodeType::Delay, TEXT("Join"))};
	for (int32 Index = 767; Index >= 0; --Index)
	{ Long->Nodes.Add(Flow(FName(*FString::Printf(TEXT("A%d"), Index)), ETerDialogueNodeType::Delay, Index == 767 ? FName(TEXT("Join")) : FName(*FString::Printf(TEXT("A%d"), Index + 1)))); }
	FText Validation;
	TestTrue(TEXT("Long authoring lane validates without recursive stack traversal"), Long->ValidateDialogue(Validation, false, false));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDialogueCinematicAuthoringTest, "Ter.Dialogue.Authoring.DelayAndCinematicSchema",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerDialogueCinematicAuthoringTest::RunTest(const FString&)
{
	const FString Source = TEXT(R"JSON({"schemaVersion":7,"executionMode":"CinematicOnly","dialogueId":"DelayTest","entryNodeId":"Entry","nodes":[
		{"nodeId":"Entry","type":"Entry","next":"Pause"},
		{"nodeId":"Pause","type":"Delay","seconds":1.5,"next":"End"},
		{"nodeId":"End","type":"End"}]})JSON");
	FTerDialogueRuleSet Rules; FString Error;
	if (!TestTrue(TEXT("Loads rules"), FTerDialogueCompiler::LoadRuleSet(TEXT("Config/Dialogue/DialogueRules.json"), Rules, Error)) || Rules.Rules.IsEmpty()) { return false; }
	auto* Asset = NewObject<UTerDialogueScriptDataAsset>();
	TArray<FName> Speakers; TArray<FTerDialogueLocalizationSourceRecord> Records;
	auto Parse = [&](const FString& Json) { return FTerDialogueCompiler::ParseSource(Json, Rules.Rules[0], *Asset, Speakers, Records, Error); };
	TestTrue(TEXT("Compiler accepts cinematic delay"), Parse(Source));
	TestEqual(TEXT("Mode retained"), Asset->ExecutionMode, ETerDialogueExecutionMode::CinematicOnly);
	if (Asset->Nodes.Num() == 3)
	{
		TestEqual(TEXT("Delay duration retained"), Asset->Nodes[1].DelaySeconds, 1.5f);
		TestEqual(TEXT("Delay target retained"), Asset->Nodes[1].NextNodeId, FName(TEXT("End")));
	}
	TestTrue(TEXT("Control-only source requires no localization texts"), Records.IsEmpty());
	TestFalse(TEXT("Older source cannot silently ignore new mode"), Parse(Source.Replace(TEXT("\"schemaVersion\":7"), TEXT("\"schemaVersion\":6"))));
	TestFalse(TEXT("Unknown mode rejected"), Parse(Source.Replace(TEXT("CinematicOnly"), TEXT("Typo"))));
	TestFalse(TEXT("Negative seconds rejected"), Parse(Source.Replace(TEXT("1.5"), TEXT("-1"))));
	TestFalse(TEXT("String seconds rejected"), Parse(Source.Replace(TEXT("1.5"), TEXT("\"1.5\""))));
	TestFalse(TEXT("Overflowing seconds rejected"), Parse(Source.Replace(TEXT("1.5"), TEXT("1e100"))));
	TestFalse(TEXT("Missing seconds rejected"), Parse(Source.Replace(TEXT("\"seconds\":1.5,"), TEXT(""))));
	TestTrue(TEXT("Omitted mode defaults to ordinary Dialogue"), Parse(Source.Replace(TEXT("\"executionMode\":\"CinematicOnly\","), TEXT(""))));
	TestEqual(TEXT("Mode resets on reused parse destination"), Asset->ExecutionMode, ETerDialogueExecutionMode::Dialogue);
	auto* Graph = NewObject<UTerDialogueEdGraph>(); Graph->Schema = UTerDialogueEdGraphSchema::StaticClass();
	auto* Node = NewObject<UTerDialogueEdGraphNode>(Graph); Node->NodeType = ETerDialogueNodeType::Delay; Node->NodeId = TEXT("Pause");
	Node->AllocateDefaultPins();
	TestNotNull(TEXT("Delay has FLOW IN"), Node->GetInputPin());
	TestNotNull(TEXT("Delay has NEXT output"), Node->GetOutputPin(UTerDialogueEdGraphNode::NextPinName));
	TestEqual(TEXT("Delay default seconds"), Node->DelaySeconds, 1.f);
	TestTrue(TEXT("Delay title shows duration"), Node->GetNodeTitle(ENodeTitleType::FullTitle).ToString().Contains(TEXT("1s")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDialogueVisibilityAuthoringTest, "Ter.Dialogue.Authoring.UIVisibilitySchemaAndHiddenRoutes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerDialogueVisibilityAuthoringTest::RunTest(const FString&)
{
	const FString Source = TEXT(R"JSON({"schemaVersion":8,"dialogueId":"Visibility","entryNodeId":"Entry","nodes":[
	{"nodeId":"Entry","type":"Entry","next":"Hide"},
	{"nodeId":"Hide","type":"SetUIVisibility","visible":false,"next":"Show"},
	{"nodeId":"Show","type":"SetUIVisibility","visible":true,"next":"Line"},
	{"nodeId":"Line","type":"Line","speakerId":"Guide","text":{"textId":"Text.Line","source":"Hello"},"next":"End"},
	{"nodeId":"End","type":"End"}]})JSON");
	FTerDialogueRuleSet Rules; FString Error;
	if (!FTerDialogueCompiler::LoadRuleSet(TEXT("Config/Dialogue/DialogueRules.json"), Rules, Error) || Rules.Rules.IsEmpty()) { AddError(Error); return false; }
	auto* Asset = NewObject<UTerDialogueScriptDataAsset>(); TArray<FName> Speakers; TArray<FTerDialogueLocalizationSourceRecord> Records;
	auto Parse = [&](const FString& Json) { return FTerDialogueCompiler::ParseSource(Json, Rules.Rules[0], *Asset, Speakers, Records, Error); };
	TestTrue(TEXT("Hide and show before manual line compiles"), Parse(Source));
	TestFalse(TEXT("Hidden manual route rejected"), Parse(Source.Replace(TEXT("\"visible\":true"), TEXT("\"visible\":false"))));
	TestFalse(TEXT("Boolean strings rejected"), Parse(Source.Replace(TEXT("\"visible\":false"), TEXT("\"visible\":\"false\""))));
	TestFalse(TEXT("Older schema rejects visibility nodes"), Parse(Source.Replace(TEXT("\"schemaVersion\":8"), TEXT("\"schemaVersion\":7"))));
	TestTrue(TEXT("Reparse valid source"), Parse(Source));
	FTerDialogueNodeData Branch; Branch.NodeId = TEXT("Branch"); Branch.Type = ETerDialogueNodeType::Branch; Branch.DefaultNodeId = TEXT("Show");
	FTerDialogueBranchCase Route; Route.CaseId = TEXT("Hidden"); Route.TargetNodeId = TEXT("Line"); Branch.BranchCases.Add(Route);
	Asset->Nodes[1].NextNodeId = Branch.NodeId; Asset->Nodes.Add(Branch); FText ValidationError;
	TestFalse(TEXT("Visible merge route cannot mask hidden route"), Asset->ValidateDialogue(ValidationError, false, false));
	auto* Graph = NewObject<UTerDialogueEdGraph>(); Graph->Schema = UTerDialogueEdGraphSchema::StaticClass();
	auto* Node = NewObject<UTerDialogueEdGraphNode>(Graph); Node->NodeType = ETerDialogueNodeType::SetUIVisibility;
	Node->NodeId = TEXT("Hide"); Node->bUIVisible = false; Node->AllocateDefaultPins();
	TestNotNull(TEXT("Visibility input pin"), Node->GetInputPin());
	TestNotNull(TEXT("Visibility next pin"), Node->GetOutputPin(UTerDialogueEdGraphNode::NextPinName));
	TestTrue(TEXT("Hide state visible in node title"), Node->GetNodeTitle(ENodeTitleType::FullTitle).ToString().Contains(TEXT("HIDE")));
	return true;
}

#endif
