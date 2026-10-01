#if WITH_DEV_AUTOMATION_TESTS

#include "Dialogue/TerDialogueContext.h"
#include "Dialogue/TerDialogueRunner.h"
#include "Dialogue/TerDialogueScriptDataAsset.h"
#include "Dialogue/TerDialogueSettings.h"
#include "Dialogue/TerDialogueSpeakerDataAsset.h"
#include "Internationalization/StringTable.h"
#include "Internationalization/StringTableCore.h"
#include "Internationalization/StringTableRegistry.h"
#include "Misc/AutomationTest.h"

namespace
{
	const FName TestProviderId(TEXT("BP_TestProvider"));

	FTerDialogueNodeData MakeFlowNode(
		const FName NodeId,
		const ETerDialogueNodeType Type,
		const FName NextNodeId = NAME_None)
	{
		FTerDialogueNodeData Node;
		Node.NodeId = NodeId;
		Node.Type = Type;
		Node.NextNodeId = NextNodeId;
		return Node;
	}

	FTerDialogueFormatBinding MakeBinding(
		const FName Name,
		const ENKMTextFormatArgumentType Type,
		const FName Key)
	{
		FTerDialogueFormatBinding Binding;
		Binding.ArgumentName = Name;
		Binding.ArgumentType = Type;
		Binding.ProviderId = TestProviderId;
		Binding.ValueKey = Key;
		return Binding;
	}

	UTerDialogueValueMapProvider* CreateTestProvider(UObject* Outer)
	{
		const FTerDialogueProviderRegistration* Registration =
			GetDefault<UTerDialogueSettings>()->FindProvider(TestProviderId);
		UClass* ProviderClass = Registration ? Registration->ProviderClass.LoadSynchronous() : nullptr;
		return ProviderClass ? NewObject<UTerDialogueValueMapProvider>(Outer, ProviderClass) : nullptr;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerDialogueContextProviderTest,
	"Ter.Dialogue.Runtime.ContextResolvesTypedArguments",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDialogueContextProviderTest::RunTest(const FString& Parameters)
{
	UTerDialogueContext* Context = NewObject<UTerDialogueContext>();
	UTerDialogueValueMapProvider* Provider = CreateTestProvider(Context);
	if (!TestNotNull(TEXT("Configured test provider class loads"), Provider))
	{
		return false;
	}
	Provider->DeclaredValues.Reset();
	FTerDialogueProvidedValueDescriptor PlayerNameDescriptor;
	PlayerNameDescriptor.ValueKey = TEXT("PlayerName");
	PlayerNameDescriptor.ValueType = ENKMTextFormatArgumentType::Text;
	PlayerNameDescriptor.DisplayName = FText::FromString(TEXT("Player Name"));
	Provider->DeclaredValues.Add(PlayerNameDescriptor);
	TArray<FTerDialogueProvidedValueDescriptor> ProviderSchema;
	ITerDialogueContextProvider::Execute_GetDialogueValueDescriptors(Provider, ProviderSchema);
	TestEqual(TEXT("Provider exposes its declared editor schema"), ProviderSchema.Num(), 1);
	TestEqual(TEXT("Provider schema keeps a stable value key"),
		ProviderSchema[0].ValueKey, FName(TEXT("PlayerName")));
	Provider->SetText(TEXT("PlayerName"), FText::FromString(TEXT("Ari")));
	Provider->SetInteger(TEXT("ItemCount"), 3);
	if (!TestTrue(TEXT("Provider registers under its configured id"), Context->RegisterProvider(TestProviderId, Provider)))
	{
		return false;
	}

	const TArray<FTerDialogueFormatBinding> Bindings = {
		MakeBinding(TEXT("PlayerName"), ENKMTextFormatArgumentType::Text, TEXT("PlayerName")),
		MakeBinding(TEXT("Count"), ENKMTextFormatArgumentType::Integer, TEXT("ItemCount"))};
	TArray<FNKMTextFormatArgument> Arguments;
	TArray<FTerDialogueDiagnostic> Diagnostics;
	TestTrue(TEXT("Typed arguments resolve"), Context->ResolveArguments(Bindings, Arguments, Diagnostics));
	TestEqual(TEXT("Two arguments resolve"), Arguments.Num(), 2);
	TestTrue(TEXT("Successful resolution has no diagnostics"), Diagnostics.IsEmpty());

	TArray<FTerDialogueFormatBinding> InvalidBindings = Bindings;
	InvalidBindings[1].ArgumentType = ENKMTextFormatArgumentType::Text;
	TestFalse(TEXT("Type mismatch fails"), Context->ResolveArguments(InvalidBindings, Arguments, Diagnostics));
	TestEqual(TEXT("Type mismatch reports one diagnostic"), Diagnostics.Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerDialogueRunnerTest,
	"Ter.Dialogue.Runtime.RunnerFormatsChoicesAndSubDialogue",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDialogueRunnerTest::RunTest(const FString& Parameters)
{
	const FName RuntimeTableId(
		TEXT("/Game/NetKarma/Localization/StringTables/ST_Ter_DialogueRuntimeTest.ST_Ter_DialogueRuntimeTest"));
	UStringTable* StringTable = NewObject<UStringTable>();
	StringTable->GetMutableStringTable()->SetNamespace(TEXT("Ter.DialogueRuntimeTest"));
	StringTable->GetMutableStringTable()->SetSourceString(TEXT("Line"), TEXT("Hello {PlayerName}"), FString());
	StringTable->GetMutableStringTable()->SetSourceString(
		TEXT("Choice.Items"), TEXT("{Count} {Count}|plural(one=item,other=items)"), FString());
	StringTable->GetMutableStringTable()->SetSourceString(TEXT("Choice.End"), TEXT("Finish"), FString());
	StringTable->GetMutableStringTable()->SetSourceString(TEXT("Child.Line"), TEXT("Child {PlayerName}"), FString());
	FStringTableRegistry::Get().RegisterStringTable(RuntimeTableId, StringTable->GetMutableStringTable());

	UTerDialogueSpeakerDataAsset* Speaker = NewObject<UTerDialogueSpeakerDataAsset>();
	Speaker->SpeakerId = TEXT("Speaker.Guide");

	UTerDialogueScriptDataAsset* Child = NewObject<UTerDialogueScriptDataAsset>(
		GetTransientPackage(), TEXT("TerDialogueRuntimeChild"));
	Child->DialogueId = TEXT("Test.Child");
	Child->EntryNodeId = TEXT("Child.Entry");
	Child->SpeakerAssets.Add(Speaker);
	Child->Nodes.Add(MakeFlowNode(TEXT("Child.Entry"), ETerDialogueNodeType::Entry, TEXT("Child.Line")));
	FTerDialogueNodeData& ChildLine = Child->Nodes.Add_GetRef(
		MakeFlowNode(TEXT("Child.Line"), ETerDialogueNodeType::Line, TEXT("Child.Return")));
	ChildLine.SpeakerId = Speaker->SpeakerId;
	ChildLine.TextId = TEXT("Child.Line");
	ChildLine.ContentText = FNKMTextRef(RuntimeTableId, TEXT("Child.Line"));
	ChildLine.FormatBindings.Add(
		MakeBinding(TEXT("PlayerName"), ENKMTextFormatArgumentType::Text, TEXT("PlayerName")));
	Child->Nodes.Add(MakeFlowNode(TEXT("Child.Return"), ETerDialogueNodeType::Return));

	UTerDialogueScriptDataAsset* Script = NewObject<UTerDialogueScriptDataAsset>();
	Script->DialogueId = TEXT("Test.Root");
	Script->EntryNodeId = TEXT("Root.Entry");
	Script->SpeakerAssets.Add(Speaker);
	Script->Nodes.Add(MakeFlowNode(TEXT("Root.Entry"), ETerDialogueNodeType::Entry, TEXT("Root.Line")));
	FTerDialogueNodeData& Line = Script->Nodes.Add_GetRef(
		MakeFlowNode(TEXT("Root.Line"), ETerDialogueNodeType::Line, TEXT("Root.Choice")));
	Line.SpeakerId = Speaker->SpeakerId;
	Line.TextId = TEXT("Line");
	Line.ContentText = FNKMTextRef(RuntimeTableId, TEXT("Line"));
	Line.FormatBindings.Add(
		MakeBinding(TEXT("PlayerName"), ENKMTextFormatArgumentType::Text, TEXT("PlayerName")));

	FTerDialogueNodeData& ChoiceNode = Script->Nodes.Add_GetRef(
		MakeFlowNode(TEXT("Root.Choice"), ETerDialogueNodeType::Choice));
	FTerDialogueChoice& ItemsChoice = ChoiceNode.Choices.AddDefaulted_GetRef();
	ItemsChoice.ChoiceId = TEXT("Option.Items");
	ItemsChoice.TextId = TEXT("Choice.Items");
	ItemsChoice.LabelText = FNKMTextRef(RuntimeTableId, TEXT("Choice.Items"));
	ItemsChoice.TargetNodeId = TEXT("Root.SubDialogue");
	ItemsChoice.FormatBindings.Add(
		MakeBinding(TEXT("Count"), ENKMTextFormatArgumentType::Integer, TEXT("ItemCount")));
	FTerDialogueChoice& EndChoice = ChoiceNode.Choices.AddDefaulted_GetRef();
	EndChoice.ChoiceId = TEXT("Option.End");
	EndChoice.TextId = TEXT("Choice.End");
	EndChoice.LabelText = FNKMTextRef(RuntimeTableId, TEXT("Choice.End"));
	EndChoice.TargetNodeId = TEXT("Root.End");

	FTerDialogueNodeData& SubDialogue = Script->Nodes.Add_GetRef(
		MakeFlowNode(TEXT("Root.SubDialogue"), ETerDialogueNodeType::SubDialogue, TEXT("Root.End")));
	SubDialogue.SubDialogueAsset = FSoftObjectPath(Child);
	Script->Nodes.Add(MakeFlowNode(TEXT("Root.End"), ETerDialogueNodeType::End));

	UTerDialogueContext* Context = NewObject<UTerDialogueContext>();
	UTerDialogueValueMapProvider* Provider = CreateTestProvider(Context);
	if (!TestNotNull(TEXT("Configured test provider class loads"), Provider))
	{
		FStringTableRegistry::Get().UnregisterStringTable(RuntimeTableId);
		return false;
	}
	Provider->SetText(TEXT("PlayerName"), FText::FromString(TEXT("Ari")));
	Provider->SetInteger(TEXT("ItemCount"), 3);
	if (!TestTrue(TEXT("Provider registers under its configured id"), Context->RegisterProvider(TestProviderId, Provider)))
	{
		FStringTableRegistry::Get().UnregisterStringTable(RuntimeTableId);
		return false;
	}

	FText ValidationError;
	if (!Child->ValidateDialogue(ValidationError) || !Script->ValidateDialogue(ValidationError))
	{
		AddError(FString::Printf(TEXT("Runtime test Dialogue is invalid: %s"), *ValidationError.ToString()));
		FStringTableRegistry::Get().UnregisterStringTable(RuntimeTableId);
		return false;
	}

	UTerDialogueRunner* Runner = NewObject<UTerDialogueRunner>();
	TestTrue(TEXT("Runner starts"), Runner->StartDialogue(Script, Context));
	TestEqual(TEXT("Runner waits on first line"), Runner->GetState(), ETerDialogueRunnerState::WaitingForContinue);
	TestEqual(TEXT("Line is formatted before UI receives it"), Runner->GetCurrentLine().Content.ToString(), FString(TEXT("Hello Ari")));
	TestTrue(TEXT("Continue reaches choices"), Runner->ContinueDialogue());
	TestEqual(TEXT("Runner waits for a choice"), Runner->GetState(), ETerDialogueRunnerState::WaitingForChoice);
	if (!TestEqual(TEXT("Both choices are presented"), Runner->GetCurrentChoices().Choices.Num(), 2))
	{
		FStringTableRegistry::Get().UnregisterStringTable(RuntimeTableId);
		return false;
	}
	TestEqual(TEXT("Plural choice is formatted"), Runner->GetCurrentChoices().Choices[0].Label.ToString(), FString(TEXT("3 items")));
	TestTrue(TEXT("Selecting a choice enters the loaded SubDialogue"), Runner->SelectChoice(TEXT("Option.Items")));
	TestEqual(TEXT("Child line is presented"), Runner->GetCurrentLine().Content.ToString(), FString(TEXT("Child Ari")));
	TestTrue(TEXT("Continuing child line completes root flow"), Runner->ContinueDialogue());
	TestEqual(TEXT("Runner completes after child Return"), Runner->GetState(), ETerDialogueRunnerState::Completed);
	FStringTableRegistry::Get().UnregisterStringTable(RuntimeTableId);
	return true;
}

#endif
