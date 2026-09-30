#if WITH_DEV_AUTOMATION_TESTS

#include "Dialogue/NKMDialogueContext.h"
#include "Dialogue/NKMDialogueRunner.h"
#include "Dialogue/NKMDialogueScriptDataAsset.h"
#include "Dialogue/NKMDialogueSpeakerDataAsset.h"
#include "Internationalization/StringTable.h"
#include "Internationalization/StringTableCore.h"
#include "Internationalization/StringTableRegistry.h"
#include "Misc/AutomationTest.h"

namespace
{
	FNKMDialogueNodeData MakeFlowNode(
		const FName NodeId,
		const ENKMDialogueNodeType Type,
		const FName NextNodeId = NAME_None)
	{
		FNKMDialogueNodeData Node;
		Node.NodeId = NodeId;
		Node.Type = Type;
		Node.NextNodeId = NextNodeId;
		return Node;
	}

	FNKMDialogueFormatBinding MakeBinding(
		const FName Name,
		const ENKMTextFormatArgumentType Type,
		const FName Key)
	{
		FNKMDialogueFormatBinding Binding;
		Binding.ArgumentName = Name;
		Binding.ArgumentType = Type;
		Binding.ProviderId = TEXT("Variables");
		Binding.ValueKey = Key;
		return Binding;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FNKMDialogueContextProviderTest,
	"NetKarma.Dialogue.Runtime.ContextResolvesTypedArguments",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMDialogueContextProviderTest::RunTest(const FString& Parameters)
{
	UNKMDialogueContext* Context = NewObject<UNKMDialogueContext>();
	UNKMDialogueValueMapProvider* Provider = NewObject<UNKMDialogueValueMapProvider>(Context);
	FNKMDialogueProvidedValueDescriptor PlayerNameDescriptor;
	PlayerNameDescriptor.ValueKey = TEXT("PlayerName");
	PlayerNameDescriptor.ValueType = ENKMTextFormatArgumentType::Text;
	PlayerNameDescriptor.DisplayName = FText::FromString(TEXT("Player Name"));
	Provider->DeclaredValues.Add(PlayerNameDescriptor);
	TArray<FNKMDialogueProvidedValueDescriptor> ProviderSchema;
	INKMDialogueContextProvider::Execute_GetDialogueValueDescriptors(Provider, ProviderSchema);
	TestEqual(TEXT("Provider exposes its declared editor schema"), ProviderSchema.Num(), 1);
	TestEqual(TEXT("Provider schema keeps a stable value key"),
		ProviderSchema[0].ValueKey, FName(TEXT("PlayerName")));
	Provider->SetText(TEXT("PlayerName"), FText::FromString(TEXT("Ari")));
	Provider->SetInteger(TEXT("ItemCount"), 3);
	TestTrue(TEXT("Provider registers under a logical id"), Context->RegisterProvider(TEXT("Variables"), Provider));

	const TArray<FNKMDialogueFormatBinding> Bindings = {
		MakeBinding(TEXT("PlayerName"), ENKMTextFormatArgumentType::Text, TEXT("PlayerName")),
		MakeBinding(TEXT("Count"), ENKMTextFormatArgumentType::Integer, TEXT("ItemCount"))};
	TArray<FNKMTextFormatArgument> Arguments;
	TArray<FNKMDialogueDiagnostic> Diagnostics;
	TestTrue(TEXT("Typed arguments resolve"), Context->ResolveArguments(Bindings, Arguments, Diagnostics));
	TestEqual(TEXT("Two arguments resolve"), Arguments.Num(), 2);
	TestTrue(TEXT("Successful resolution has no diagnostics"), Diagnostics.IsEmpty());

	TArray<FNKMDialogueFormatBinding> InvalidBindings = Bindings;
	InvalidBindings[1].ArgumentType = ENKMTextFormatArgumentType::Text;
	TestFalse(TEXT("Type mismatch fails"), Context->ResolveArguments(InvalidBindings, Arguments, Diagnostics));
	TestEqual(TEXT("Type mismatch reports one diagnostic"), Diagnostics.Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FNKMDialogueRunnerTest,
	"NetKarma.Dialogue.Runtime.RunnerFormatsChoicesAndSubDialogue",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNKMDialogueRunnerTest::RunTest(const FString& Parameters)
{
	const FName RuntimeTableId(
		TEXT("/Game/NetKarma/Localization/StringTables/ST_NKM_DialogueRuntimeTest.ST_NKM_DialogueRuntimeTest"));
	UStringTable* StringTable = NewObject<UStringTable>();
	StringTable->GetMutableStringTable()->SetNamespace(TEXT("NKM.DialogueRuntimeTest"));
	StringTable->GetMutableStringTable()->SetSourceString(TEXT("Line"), TEXT("Hello {PlayerName}"), FString());
	StringTable->GetMutableStringTable()->SetSourceString(
		TEXT("Choice.Items"), TEXT("{Count} {Count}|plural(one=item,other=items)"), FString());
	StringTable->GetMutableStringTable()->SetSourceString(TEXT("Choice.End"), TEXT("Finish"), FString());
	StringTable->GetMutableStringTable()->SetSourceString(TEXT("Child.Line"), TEXT("Child {PlayerName}"), FString());
	FStringTableRegistry::Get().RegisterStringTable(RuntimeTableId, StringTable->GetMutableStringTable());

	UNKMDialogueSpeakerDataAsset* Speaker = NewObject<UNKMDialogueSpeakerDataAsset>();
	Speaker->SpeakerId = TEXT("Speaker.Guide");

	UNKMDialogueScriptDataAsset* Child = NewObject<UNKMDialogueScriptDataAsset>(
		GetTransientPackage(), TEXT("NKMDialogueRuntimeChild"));
	Child->DialogueId = TEXT("Test.Child");
	Child->EntryNodeId = TEXT("Child.Entry");
	Child->SpeakerAssets.Add(Speaker);
	Child->Nodes.Add(MakeFlowNode(TEXT("Child.Entry"), ENKMDialogueNodeType::Entry, TEXT("Child.Line")));
	FNKMDialogueNodeData& ChildLine = Child->Nodes.Add_GetRef(
		MakeFlowNode(TEXT("Child.Line"), ENKMDialogueNodeType::Line, TEXT("Child.Return")));
	ChildLine.SpeakerId = Speaker->SpeakerId;
	ChildLine.TextId = TEXT("Child.Line");
	ChildLine.ContentText = FNKMTextRef(RuntimeTableId, TEXT("Child.Line"));
	ChildLine.FormatBindings.Add(
		MakeBinding(TEXT("PlayerName"), ENKMTextFormatArgumentType::Text, TEXT("PlayerName")));
	Child->Nodes.Add(MakeFlowNode(TEXT("Child.Return"), ENKMDialogueNodeType::Return));

	UNKMDialogueScriptDataAsset* Script = NewObject<UNKMDialogueScriptDataAsset>();
	Script->DialogueId = TEXT("Test.Root");
	Script->EntryNodeId = TEXT("Root.Entry");
	Script->SpeakerAssets.Add(Speaker);
	Script->Nodes.Add(MakeFlowNode(TEXT("Root.Entry"), ENKMDialogueNodeType::Entry, TEXT("Root.Line")));
	FNKMDialogueNodeData& Line = Script->Nodes.Add_GetRef(
		MakeFlowNode(TEXT("Root.Line"), ENKMDialogueNodeType::Line, TEXT("Root.Choice")));
	Line.SpeakerId = Speaker->SpeakerId;
	Line.TextId = TEXT("Line");
	Line.ContentText = FNKMTextRef(RuntimeTableId, TEXT("Line"));
	Line.FormatBindings.Add(
		MakeBinding(TEXT("PlayerName"), ENKMTextFormatArgumentType::Text, TEXT("PlayerName")));

	FNKMDialogueNodeData& ChoiceNode = Script->Nodes.Add_GetRef(
		MakeFlowNode(TEXT("Root.Choice"), ENKMDialogueNodeType::Choice));
	FNKMDialogueChoice& ItemsChoice = ChoiceNode.Choices.AddDefaulted_GetRef();
	ItemsChoice.ChoiceId = TEXT("Option.Items");
	ItemsChoice.TextId = TEXT("Choice.Items");
	ItemsChoice.LabelText = FNKMTextRef(RuntimeTableId, TEXT("Choice.Items"));
	ItemsChoice.TargetNodeId = TEXT("Root.SubDialogue");
	ItemsChoice.FormatBindings.Add(
		MakeBinding(TEXT("Count"), ENKMTextFormatArgumentType::Integer, TEXT("ItemCount")));
	FNKMDialogueChoice& EndChoice = ChoiceNode.Choices.AddDefaulted_GetRef();
	EndChoice.ChoiceId = TEXT("Option.End");
	EndChoice.TextId = TEXT("Choice.End");
	EndChoice.LabelText = FNKMTextRef(RuntimeTableId, TEXT("Choice.End"));
	EndChoice.TargetNodeId = TEXT("Root.End");

	FNKMDialogueNodeData& SubDialogue = Script->Nodes.Add_GetRef(
		MakeFlowNode(TEXT("Root.SubDialogue"), ENKMDialogueNodeType::SubDialogue, TEXT("Root.End")));
	SubDialogue.SubDialogueAsset = FSoftObjectPath(Child);
	Script->Nodes.Add(MakeFlowNode(TEXT("Root.End"), ENKMDialogueNodeType::End));

	UNKMDialogueContext* Context = NewObject<UNKMDialogueContext>();
	UNKMDialogueValueMapProvider* Provider = NewObject<UNKMDialogueValueMapProvider>(Context);
	Provider->SetText(TEXT("PlayerName"), FText::FromString(TEXT("Ari")));
	Provider->SetInteger(TEXT("ItemCount"), 3);
	Context->RegisterProvider(TEXT("Variables"), Provider);

	UNKMDialogueRunner* Runner = NewObject<UNKMDialogueRunner>();
	TestTrue(TEXT("Runner starts"), Runner->StartDialogue(Script, Context));
	TestEqual(TEXT("Runner waits on first line"), Runner->GetState(), ENKMDialogueRunnerState::WaitingForContinue);
	TestEqual(TEXT("Line is formatted before UI receives it"), Runner->GetCurrentLine().Content.ToString(), FString(TEXT("Hello Ari")));
	TestTrue(TEXT("Continue reaches choices"), Runner->ContinueDialogue());
	TestEqual(TEXT("Runner waits for a choice"), Runner->GetState(), ENKMDialogueRunnerState::WaitingForChoice);
	TestEqual(TEXT("Plural choice is formatted"), Runner->GetCurrentChoices().Choices[0].Label.ToString(), FString(TEXT("3 items")));
	TestTrue(TEXT("Selecting a choice enters the loaded SubDialogue"), Runner->SelectChoice(TEXT("Option.Items")));
	TestEqual(TEXT("Child line is presented"), Runner->GetCurrentLine().Content.ToString(), FString(TEXT("Child Ari")));
	TestTrue(TEXT("Continuing child line completes root flow"), Runner->ContinueDialogue());
	TestEqual(TEXT("Runner completes after child Return"), Runner->GetState(), ENKMDialogueRunnerState::Completed);
	FStringTableRegistry::Get().UnregisterStringTable(RuntimeTableId);
	return true;
}

#endif
