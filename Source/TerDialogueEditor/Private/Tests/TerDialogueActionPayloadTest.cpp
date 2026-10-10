#if WITH_DEV_AUTOMATION_TESTS

#include "Dialogue/TerDialogueActionPayload.h"
#include "Dialogue/TerDialogueGameplayTags.h"
#include "Dialogue/TerDialogueScriptDataAsset.h"
#include "Dialogue/TerDialogueSettings.h"
#include "Dom/JsonObject.h"
#include "EdGraph/EdGraphPin.h"
#include "Misc/AutomationTest.h"
#include "TerDialogueCompiler.h"
#include "TerDialogueGraphEditorTypes.h"
#include "UObject/UnrealType.h"
#include "UObject/StrongObjectPtr.h"
#include "UI/Tests/TerDialogueUITestPayload.h"
#include <limits>

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDialogueActionPayloadTest, "Ter.Dialogue.Actions.TypedPayloadRoundTripAndValidation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerDialogueActionPayloadTest::RunTest(const FString&)
{
	TGuardValue<TArray<FTerDialogueActionSchema>> Guard(GetMutableDefault<UTerDialogueSettings>()->ActionSchemas, {});
	FTerDialogueActionSchema Schema; Schema.ActionTag = TerDialogueTags::Action_Request;
	Schema.DefaultPayload.InitializeAs<FTerDialogueMovePayload>();
	GetMutableDefault<UTerDialogueSettings>()->ActionSchemas.Add(Schema);
	FInstancedStruct Payload = Schema.DefaultPayload;
	auto& Move = Payload.GetMutable<FTerDialogueMovePayload>();
	Move.TargetKey = TEXT("Cube"); Move.Offset = FVector(10, 20, 30); Move.Duration = 2.5f; Move.bRelative = false;
	FText Error; TSharedPtr<FJsonObject> Json;
	TestTrue(TEXT("Typed payload exports"), TerDialogueActionPayload::Export(Schema.ActionTag, 1, Payload, Json, Error));
	if (!Json) { AddError(Error.ToString()); return false; }
	TestTrue(TEXT("Exact reflection names are preserved"), Json->HasField(TEXT("TargetKey")) && Json->HasField(TEXT("Duration")));
	FInstancedStruct Imported;
	TestTrue(TEXT("Typed payload imports"), TerDialogueActionPayload::Import(Schema.ActionTag, 1, Json, Imported, Error));
	if (Imported.IsValid())
	{
		const auto& RoundTrip = Imported.Get<FTerDialogueMovePayload>();
		TestEqual(TEXT("Name round trip"), RoundTrip.TargetKey, Move.TargetKey);
		TestEqual(TEXT("Vector round trip"), RoundTrip.Offset, Move.Offset);
		TestEqual(TEXT("Float round trip"), RoundTrip.Duration, Move.Duration);
		TestEqual(TEXT("Bool round trip"), RoundTrip.bRelative, Move.bRelative);
	}
	FString ConfigText;
	TestTrue(TEXT("InstancedStruct exports for config"), Payload.ExportTextItem(ConfigText, FInstancedStruct(), nullptr, PPF_None, nullptr));
	const TCHAR* Buffer = *ConfigText;
	FInstancedStruct ConfigPayload;
	TestTrue(TEXT("InstancedStruct restores from config text"), ConfigPayload.ImportTextItem(Buffer, PPF_None, nullptr, GWarn));
	TestEqual(TEXT("Config round trip preserves struct type"), ConfigPayload.GetScriptStruct(), Payload.GetScriptStruct());
	FString SchemaConfigText;
	auto* Settings = GetMutableDefault<UTerDialogueSettings>();
	auto* CatalogProperty = FindFProperty<FProperty>(Settings->GetClass(), GET_MEMBER_NAME_CHECKED(UTerDialogueSettings, ActionSchemas));
	CatalogProperty->ExportText_Direct(SchemaConfigText, &Settings->ActionSchemas, nullptr, Settings, PPF_None);
	auto* RestoredSettings = NewObject<UTerDialogueSettings>(); RestoredSettings->ActionSchemas.Reset();
	TestNotNull(TEXT("Action schema catalog imports from config text"), CatalogProperty->ImportText_Direct(*SchemaConfigText, &RestoredSettings->ActionSchemas, RestoredSettings, PPF_None));
	if (!RestoredSettings->ActionSchemas.IsEmpty())
	{
		TestEqual(TEXT("Catalog retains Action Tag"), RestoredSettings->ActionSchemas[0].ActionTag, Schema.ActionTag);
		TestEqual(TEXT("Catalog retains payload type"), RestoredSettings->ActionSchemas[0].DefaultPayload.GetScriptStruct(), Schema.DefaultPayload.GetScriptStruct());
	}
	TestFalse(TEXT("Schema version mismatch rejected"), TerDialogueActionPayload::Import(Schema.ActionTag, 2, Json, Imported, Error));
	Json->SetStringField(TEXT("Duration"), TEXT("2.5"));
	TestFalse(TEXT("Numeric strings are not silently coerced"), TerDialogueActionPayload::Import(Schema.ActionTag, 1, Json, Imported, Error));
	Json->SetNumberField(TEXT("Duration"), 2.5);
	Json->SetStringField(TEXT("duration"), TEXT("wrong case"));
	TestFalse(TEXT("Unknown/case mismatched field is rejected"), TerDialogueActionPayload::Import(Schema.ActionTag, 1, Json, Imported, Error));
	Json->RemoveField(TEXT("duration")); Json->SetStringField(TEXT("bRelative"), TEXT("false"));
	TestFalse(TEXT("Bool string is not silently coerced"), TerDialogueActionPayload::Import(Schema.ActionTag, 1, Json, Imported, Error));
	Json->SetBoolField(TEXT("bRelative"), false);
	Move.Duration = std::numeric_limits<float>::infinity();
	TestFalse(TEXT("Non-finite native payload rejected"), TerDialogueActionPayload::Validate(Schema.ActionTag, 1, Payload, Error));
	GetMutableDefault<UTerDialogueSettings>()->ActionSchemas.Add(Schema);
	TestFalse(TEXT("Duplicate tag registrations rejected"), TerDialogueActionPayload::Import(Schema.ActionTag, 1, Json, Imported, Error));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDialogueActionAuthoringTest, "Ter.Dialogue.Actions.TypedPayloadCompilerAndEditor",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerDialogueActionAuthoringTest::RunTest(const FString&)
{
	TGuardValue<TArray<FTerDialogueActionSchema>> Guard(GetMutableDefault<UTerDialogueSettings>()->ActionSchemas, {});
	FTerDialogueActionSchema Schema; Schema.ActionTag = TerDialogueTags::Action_Request;
	Schema.DefaultPayload.InitializeAs<FTerDialogueMovePayload>();
	GetMutableDefault<UTerDialogueSettings>()->ActionSchemas.Add(Schema);
	const FString Source = FString::Printf(TEXT("{\"schemaVersion\":6,\"dialogueId\":\"PayloadTest\",\"entryNodeId\":\"Entry\",\"nodes\":[")
		TEXT("{\"nodeId\":\"Entry\",\"type\":\"Entry\",\"next\":\"Action\"},")
		TEXT("{\"nodeId\":\"Action\",\"type\":\"Action\",\"actionTag\":\"%s\",\"next\":\"End\",\"payloadVersion\":1,")
		TEXT("\"payload\":{\"TargetKey\":\"Cube\",\"Duration\":2.5,\"bRelative\":false},\"parameters\":{\"Legacy\":\"Kept\"}},")
		TEXT("{\"nodeId\":\"End\",\"type\":\"End\"}]}"), *Schema.ActionTag.ToString());
	FTerDialogueRuleSet Rules; FString Error;
	if (!TestTrue(TEXT("Loads rule"), FTerDialogueCompiler::LoadRuleSet(TEXT("Config/Dialogue/DialogueRules.json"), Rules, Error)) || Rules.Rules.IsEmpty()) { return false; }
	UTerDialogueScriptDataAsset* Asset = NewObject<UTerDialogueScriptDataAsset>();
	TArray<FName> Speakers; TArray<FTerDialogueLocalizationSourceRecord> Records;
	TestTrue(TEXT("Compiler accepts registered typed payload"), FTerDialogueCompiler::ParseSource(Source, Rules.Rules[0], *Asset, Speakers, Records, Error));
	if (Asset->Nodes.Num() >= 2)
	{
		TestTrue(TEXT("Compiled Action carries struct"), Asset->Nodes[1].ActionPayload.IsValid());
		TestEqual(TEXT("Legacy parameters are independently retained"), Asset->Nodes[1].ActionData.Num(), 1);
		TestEqual(TEXT("Payload version retained"), Asset->Nodes[1].ActionPayloadVersion, 1);
	}
	TestFalse(TEXT("Typed fields cannot be placed in an older schema"), FTerDialogueCompiler::ParseSource(
		Source.Replace(TEXT("\"schemaVersion\":6"), TEXT("\"schemaVersion\":5")), Rules.Rules[0], *Asset, Speakers, Records, Error));
	TestFalse(TEXT("Misspelled field fails compilation"), FTerDialogueCompiler::ParseSource(
		Source.Replace(TEXT("TargetKey"), TEXT("targetKey")), Rules.Rules[0], *Asset, Speakers, Records, Error));
	UTerDialogueEdGraphNode* Node = NewObject<UTerDialogueEdGraphNode>(); Node->NodeType = ETerDialogueNodeType::Action; Node->ActionTag = Schema.ActionTag;
	FPropertyChangedEvent Changed(FindFProperty<FProperty>(Node->GetClass(), GET_MEMBER_NAME_CHECKED(UTerDialogueEdGraphNode, ActionTag)));
	Node->PostEditChangeProperty(Changed);
	TestTrue(TEXT("Selecting tag initializes typed editor"), Node->ActionPayload.IsValid());
	Node->ActionPayload.Reset(); Node->ActionParameters.Add(TEXT("Legacy"), TEXT("Kept"));
	Node->PostEditChangeProperty(Changed);
	TestFalse(TEXT("Legacy action is not silently migrated"), Node->ActionPayload.IsValid());
	Node->UseRegisteredActionPayload();
	TestTrue(TEXT("Explicit schema button adopts registered type"), Node->ActionPayload.IsValid());
	const uint8* PayloadAddress = Node->ActionPayload.GetMemory();
	Node->UseRegisteredActionPayload();
	TestEqual(TEXT("Same-type reset keeps StructUtils child memory valid"), Node->ActionPayload.GetMemory(), PayloadAddress);
	TestEqual(TEXT("Explicit typed initialization preserves legacy data"), Node->ActionParameters.Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDialogueResultOptionsTest, "Ter.Dialogue.Results.EditorNestedKeyAndFieldOptions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerDialogueResultOptionsTest::RunTest(const FString&)
{
	TGuardValue<TArray<FTerDialogueActionSchema>> Guard(GetMutableDefault<UTerDialogueSettings>()->ActionSchemas, {});
	FTerDialogueActionSchema Schema; Schema.ActionTag = TerDialogueTags::Action_Request;
	Schema.DefaultResultPayload.InitializeAs<FTerDialogueUITestQTEResult>(); GetMutableDefault<UTerDialogueSettings>()->ActionSchemas.Add(Schema);
	TStrongObjectPtr<UTerDialogueEdGraph> Graph(NewObject<UTerDialogueEdGraph>());
	auto Add = [&](FName Id, ETerDialogueNodeType Type)
	{
		auto* Node = NewObject<UTerDialogueEdGraphNode>(Graph.Get()); Node->NodeId = Id; Node->NodeType = Type;
		Node->AllocateDefaultPins(); Graph->Nodes.Add(Node); return Node;
	};
	auto* Outer = Add(TEXT("Outer"), ETerDialogueNodeType::Parallel); auto* Nested = Add(TEXT("Nested"), ETerDialogueNodeType::Parallel);
	auto* A = Add(TEXT("A"), ETerDialogueNodeType::Action); auto* B = Add(TEXT("B"), ETerDialogueNodeType::Action);
	auto* Other = Add(TEXT("Other"), ETerDialogueNodeType::Delay); auto* InnerJoin = Add(TEXT("InnerJoin"), ETerDialogueNodeType::Join);
	auto* Join = Add(TEXT("Join"), ETerDialogueNodeType::Join); auto* Branch = Add(TEXT("Branch"), ETerDialogueNodeType::Branch);
	A->ResultKey = B->ResultKey = TEXT("QTE"); A->ActionTag = B->ActionTag = Schema.ActionTag;
	auto Link = [](UTerDialogueEdGraphNode* From, FName Pin, UTerDialogueEdGraphNode* To)
	{ From->FindPin(Pin)->MakeLinkTo(To->FindPin(UTerDialogueEdGraphNode::InputPinName)); };
	Link(Outer, Outer->MakeParallelPinName(0), Nested); Link(Outer, Outer->MakeParallelPinName(1), Other);
	Link(Outer, TEXT("JoinBoundary"), Join); Link(Nested, TEXT("JoinBoundary"), InnerJoin);
	Link(Nested, Nested->MakeParallelPinName(0), A); Link(Nested, Nested->MakeParallelPinName(1), B);
	Link(A, A->NextPinName, InnerJoin); Link(B, B->NextPinName, InnerJoin);
	Link(InnerJoin, InnerJoin->NextPinName, Join); Link(Other, Other->NextPinName, Join);
	const auto Keys = Branch->GetActionResultKeys();
	TestTrue(TEXT("Dropdown includes outer/inner lane key"), Keys.Contains(TEXT("Nested.A.QTE")));
	TestTrue(TEXT("Dropdown includes nested scope key"), Keys.Contains(TEXT("B.QTE")));
	TestFalse(TEXT("Dropdown does not invent unrelated lane results"), Keys.Contains(TEXT("Other.QTE")));
	Branch->BranchCases[0].ConditionSource = ETerDialogueConditionSource::ActionResult;
	Branch->BranchCases[0].Result.ResultKey = TEXT("Nested.A.QTE");
	TestTrue(TEXT("Qualified result resolves registered scalar fields"), Branch->GetActionResultFields().Contains(TEXT("Score")));
	// Editing can temporarily create a cycle: option discovery must remain bounded.
	Nested->FindPin(Nested->MakeParallelPinName(0))->BreakAllPinLinks(); Link(Nested, Nested->MakeParallelPinName(0), Nested);
	TestTrue(TEXT("Incomplete cyclic graph still returns safe option list"), Branch->GetActionResultKeys().Num() < 20);
	return true;
}

#endif
