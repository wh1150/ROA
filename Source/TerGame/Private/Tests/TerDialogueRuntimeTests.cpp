#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITORONLY_DATA

#include "Dialogue/TerDialogueContext.h"
#include "Dialogue/TerDialogueGameplayTags.h"
#include "Dialogue/TerDialogueRunner.h"
#include "Dialogue/TerDialogueScriptDataAsset.h"
#include "Dialogue/TerDialogueSettings.h"
#include "Dialogue/TerDialogueSpeakerDataAsset.h"
#include "Internationalization/StringTable.h"
#include "Internationalization/StringTableCore.h"
#include "Internationalization/StringTableRegistry.h"
#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "NKMLocalizationSettings.h"
#include "Tests/TerDialogueActionTestHandler.h"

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
		Binding.ArgumentName = Name.ToString();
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
		TEXT("/Game/Ter/Localization/StringTables/ST_Ter_DialogueRuntimeTest.ST_Ter_DialogueRuntimeTest"));
	UStringTable* StringTable = NewObject<UStringTable>();
	StringTable->GetMutableStringTable()->SetNamespace(TEXT("Ter.DialogueRuntimeTest"));
	StringTable->GetMutableStringTable()->SetSourceString(TEXT("Line"), TEXT("Hello {PlayerName}"), FString());
	StringTable->GetMutableStringTable()->SetSourceString(
		TEXT("Choice.Items"), TEXT("{Count} {Count}|plural(one=item,other=items)"), FString());
	StringTable->GetMutableStringTable()->SetSourceString(TEXT("Choice.End"), TEXT("Finish"), FString());
	StringTable->GetMutableStringTable()->SetSourceString(TEXT("Child.Line"), TEXT("Child {PlayerName}"), FString());
	StringTable->GetMutableStringTable()->SetSourceString(TEXT("Child.AfterNested"), TEXT("Resumed child {PlayerName}"), FString());
	StringTable->GetMutableStringTable()->SetSourceString(TEXT("Root.AfterChild"), TEXT("Resumed root {PlayerName}"), FString());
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
	UTerDialogueScriptDataAsset* GrandChild = NewObject<UTerDialogueScriptDataAsset>(GetTransientPackage(), TEXT("TerDialogueRuntimeGrandChild"));
	GrandChild->DialogueId = TEXT("Test.GrandChild");
	GrandChild->EntryNodeId = TEXT("GrandChild.Entry");
	GrandChild->Nodes.Add(MakeFlowNode(TEXT("GrandChild.Entry"), ETerDialogueNodeType::Entry, TEXT("GrandChild.Return")));
	GrandChild->Nodes.Add(MakeFlowNode(TEXT("GrandChild.Return"), ETerDialogueNodeType::Return));
	Child->Nodes.FindByPredicate([](const auto& Node) { return Node.NodeId == TEXT("Child.Line"); })->NextNodeId = TEXT("Child.SubDialogue");
	FTerDialogueNodeData& NestedCall = Child->Nodes.Add_GetRef(MakeFlowNode(TEXT("Child.SubDialogue"), ETerDialogueNodeType::SubDialogue, TEXT("Child.AfterNested")));
	NestedCall.SubDialogueAsset = FSoftObjectPath(GrandChild);
	FTerDialogueNodeData AfterNested = *Child->Nodes.FindByPredicate([](const auto& Node) { return Node.NodeId == TEXT("Child.Line"); });
	AfterNested.NodeId = TEXT("Child.AfterNested");
	AfterNested.TextId = TEXT("Child.AfterNested");
	AfterNested.ContentText = FNKMTextRef(RuntimeTableId, TEXT("Child.AfterNested"));
	AfterNested.NextNodeId = TEXT("Child.Return");
	Child->Nodes.Add(AfterNested);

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
		MakeFlowNode(TEXT("Root.SubDialogue"), ETerDialogueNodeType::SubDialogue, TEXT("Root.AfterChild")));
	SubDialogue.SubDialogueAsset = FSoftObjectPath(Child);
	FTerDialogueNodeData AfterChild = *Script->Nodes.FindByPredicate([](const auto& Node) { return Node.NodeId == TEXT("Root.Line"); });
	AfterChild.NodeId = TEXT("Root.AfterChild");
	AfterChild.TextId = TEXT("Root.AfterChild");
	AfterChild.ContentText = FNKMTextRef(RuntimeTableId, TEXT("Root.AfterChild"));
	AfterChild.NextNodeId = TEXT("Root.End");
	Script->Nodes.Add(AfterChild);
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
	TestTrue(TEXT("Continuing child enters and returns from nested call"), Runner->ContinueDialogue());
	TestEqual(TEXT("Nested Return resumes exact child NEXT"), Runner->GetCurrentLine().NodeId, FName(TEXT("Child.AfterNested")));
	TestTrue(TEXT("Child Return resumes parent"), Runner->ContinueDialogue());
	TestEqual(TEXT("Child Return resumes exact parent NEXT"), Runner->GetCurrentLine().NodeId, FName(TEXT("Root.AfterChild")));
	TestTrue(TEXT("Continuing resumed parent completes root flow"), Runner->ContinueDialogue());
	TestEqual(TEXT("Runner completes after child Return"), Runner->GetState(), ETerDialogueRunnerState::Completed);
	FStringTableRegistry::Get().UnregisterStringTable(RuntimeTableId);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerDialogueMessageAndTimerTest,
	"Ter.Dialogue.Runtime.MessageWaitAndTimedPresentation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDialogueMessageAndTimerTest::RunTest(const FString& Parameters)
{
	UGameInstance* Instance = NewObject<UGameInstance>(GEngine);
	{
		// Keep this isolated World independent from project String Table preload assets.
		TGuardValue<FString> RootGuard(GetMutableDefault<UNKMLocalizationSettings>()->StringTableAssetRoot.Path,
			TEXT("/Game/__TerDialogueAutomationEmpty"));
		TGuardValue<TArray<FNKMTextBindingProfile>> ProfilesGuard(GetMutableDefault<UNKMLocalizationSettings>()->TextBindingProfiles, {});
		TGuardValue<TArray<FNKMStringTableAliasOverride>> AliasesGuard(GetMutableDefault<UNKMLocalizationSettings>()->TableAliasOverrides, {});
		Instance->InitializeStandalone();
	}
	UWorld* World = Instance->GetWorld();
	UTerDialogueContext* Context = NewObject<UTerDialogueContext>(Instance);
	UTerDialogueRunner* Runner = UTerDialogueRunner::CreateDialogueRunner(Instance);
	UTerDialogueScriptDataAsset* Script = NewObject<UTerDialogueScriptDataAsset>();
	Script->DialogueId = TEXT("Test.Action");
	Script->EntryNodeId = TEXT("Entry");
	Script->Nodes.Add(MakeFlowNode(TEXT("Entry"), ETerDialogueNodeType::Entry, TEXT("Action")));
	FTerDialogueNodeData& Action = Script->Nodes.Add_GetRef(MakeFlowNode(TEXT("Action"), ETerDialogueNodeType::Action, TEXT("End")));
	Action.ActionTag = TerDialogueTags::Action_Request;
	Action.ActionWaitPolicy = ETerDialogueActionWaitPolicy::WaitForCompletion;
	Action.ActionTimeoutSeconds = 0.1f;
	Script->Nodes.Add(MakeFlowNode(TEXT("End"), ETerDialogueNodeType::End));
	FGuid RequestId;
	bool bCompleteImmediately = true;
	auto Listener = UGameplayMessageSubsystem::Get(Instance).RegisterListener<FTerDialogueActionRequest>(TerDialogueTags::Action_Request,
		[&](FGameplayTag, const FTerDialogueActionRequest& Request)
		{
			RequestId = Request.RequestId;
			if (bCompleteImmediately) { TestTrue(TEXT("Immediate receiver completes without losing response"), Request.Runner->CompleteMessageAction(Request.RequestId, true, FText())); }
		});
	TestTrue(TEXT("Immediate message starts"), Runner->StartDialogue(Script, Context));
	TestEqual(TEXT("Immediate message reaches End"), Runner->GetState(), ETerDialogueRunnerState::Completed);
	TestFalse(TEXT("Duplicate completion rejected"), Runner->CompleteMessageAction(RequestId, true, FText()));
	bCompleteImmediately = false;
	TestTrue(TEXT("Pending message starts"), Runner->StartDialogue(Script, Context));
	TestEqual(TEXT("Waits for receiver"), Runner->GetState(), ETerDialogueRunnerState::WaitingForAction);
	const FGuid OldRequest = RequestId;
	TestFalse(TEXT("Uncorrelated legacy completion cannot release message wait"), Runner->CompletePendingAction(true, FText()));
	TestTrue(TEXT("Matching delayed completion"), Runner->CompleteMessageAction(RequestId, true, FText()));
	TestTrue(TEXT("Second pending message starts"), Runner->StartDialogue(Script, Context));
	TestFalse(TEXT("Old session completion rejected"), Runner->CompleteMessageAction(OldRequest, true, FText()));
	++GFrameCounter;
	World->GetTimerManager().Tick(0.01f);
	++GFrameCounter;
	World->GetTimerManager().Tick(0.2f);
	TestEqual(TEXT("Missing completion times out"), Runner->GetState(), ETerDialogueRunnerState::Failed);
	Script->Nodes[1].ActionWaitPolicy = ETerDialogueActionWaitPolicy::FireAndForget;
	TestTrue(TEXT("Fire and forget starts"), Runner->StartDialogue(Script, Context));
	TestEqual(TEXT("Fire and forget does not wait"), Runner->GetState(), ETerDialogueRunnerState::Completed);
	Listener.Unregister();

	const FName TableId(TEXT("/Game/__TerDialogueAutomation/ST_Timer.ST_Timer"));
	UStringTable* Table = NewObject<UStringTable>();
	Table->GetMutableStringTable()->SetSourceString(TEXT("Line"), TEXT("Timed line"), FString());
	FStringTableRegistry::Get().RegisterStringTable(TableId, Table->GetMutableStringTable());
	UTerDialogueSpeakerDataAsset* Speaker = NewObject<UTerDialogueSpeakerDataAsset>();
	Speaker->SpeakerId = TEXT("Guide");
	Script->SpeakerAssets.Add(Speaker);
	FTerDialogueNodeData& Line = Script->Nodes[1];
	Line.Type = ETerDialogueNodeType::Line;
	Line.SpeakerId = Speaker->SpeakerId;
	Line.TextId = TEXT("Line");
	Line.ContentText = FNKMTextRef(TableId, TEXT("Line"));
	Line.AdvancePolicy = ETerDialogueAdvancePolicy::Timed;
	Line.MinimumDisplaySeconds = 0.1f;
	TestTrue(TEXT("Timed line starts"), Runner->StartDialogue(Script, Context));
	TestFalse(TEXT("Timed line blocks public click API"), Runner->ContinueDialogue());
	TestFalse(TEXT("Timed line reports cannot continue"), Runner->CanContinue());
	++GFrameCounter;
	World->GetTimerManager().Tick(0.01f);
	++GFrameCounter;
	World->GetTimerManager().Tick(0.2f);
	TestEqual(TEXT("Timer advances line"), Runner->GetState(), ETerDialogueRunnerState::Completed);
	TestTrue(TEXT("Timed line restarts"), Runner->StartDialogue(Script, Context));
	Runner->StopDialogue();
	++GFrameCounter;
	World->GetTimerManager().Tick(1.0f);
	TestEqual(TEXT("Stop cancels old timer"), Runner->GetState(), ETerDialogueRunnerState::Stopped);
	Line.MinimumDisplaySeconds = 0.0f;
	FText Error;
	TestFalse(TEXT("Zero timed duration rejected"), Script->ValidateDialogue(Error));
	FStringTableRegistry::Get().UnregisterStringTable(TableId);
	Runner->StopDialogue();
	Instance->Shutdown();
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerDialogueContextBranchTest,
	"Ter.Dialogue.Runtime.ContextTagsWithoutASC",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerDialogueContextBranchTest::RunTest(const FString& Parameters)
{
	UTerDialogueScriptDataAsset* Script = NewObject<UTerDialogueScriptDataAsset>();
	Script->DialogueId = TEXT("Test.Branch");
	Script->EntryNodeId = TEXT("Entry");
	Script->Nodes.Add(MakeFlowNode(TEXT("Entry"), ETerDialogueNodeType::Entry, TEXT("Branch")));
	FTerDialogueNodeData& Branch = Script->Nodes.Add_GetRef(MakeFlowNode(TEXT("Branch"), ETerDialogueNodeType::Branch));
	Branch.DefaultNodeId = TEXT("Fallback");
	FTerDialogueBranchCase& Case = Branch.BranchCases.AddDefaulted_GetRef();
	Case.CaseId = TEXT("HasTag");
	Case.Condition.Source = ETerDialogueConditionSource::DialogueContextTags;
	Case.Condition.TypeTag = TerDialogueTags::Condition_GameplayTag;
	Case.Condition.ValueTag = TerDialogueTags::Emotion_Happy;
	Case.TargetNodeId = TEXT("Matched");
	Script->Nodes.Add(MakeFlowNode(TEXT("Matched"), ETerDialogueNodeType::End));
	FTerDialogueNodeData& Fallback = Script->Nodes.Add_GetRef(MakeFlowNode(TEXT("Fallback"), ETerDialogueNodeType::Action, TEXT("Matched")));
	Fallback.ActionId = TEXT("Unhandled");
	UTerDialogueContext* Context = NewObject<UTerDialogueContext>();
	Context->DialogueTags.AddTag(TerDialogueTags::Emotion_Happy);
	UTerDialogueRunner* Runner = NewObject<UTerDialogueRunner>();
	TestTrue(TEXT("Context tag branches without target actor or ASC"), Runner->StartDialogue(Script, Context));
	TestEqual(TEXT("Matched branch reaches End"), Runner->GetState(), ETerDialogueRunnerState::Completed);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDialogueLegacyCorrelationTest, "Ter.Dialogue.Hardening.LegacyActionCorrelationAndTimeout",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerDialogueLegacyCorrelationTest::RunTest(const FString& Parameters)
{
	UGameInstance* Instance = NewObject<UGameInstance>(GEngine);
	{
		UNKMLocalizationSettings* Settings = GetMutableDefault<UNKMLocalizationSettings>();
		TGuardValue<FString> RootGuard(Settings->StringTableAssetRoot.Path, TEXT("/Game/__TerDialogueAutomationEmpty"));
		TGuardValue<TArray<FNKMTextBindingProfile>> ProfilesGuard(Settings->TextBindingProfiles, {});
		TGuardValue<TArray<FNKMStringTableAliasOverride>> AliasesGuard(Settings->TableAliasOverrides, {});
		Instance->InitializeStandalone();
	}
	UTerDialogueContext* Context = NewObject<UTerDialogueContext>(Instance);
	UTerDialogueActionTestHandler* Handler = NewObject<UTerDialogueActionTestHandler>(Context);
	Context->SetActionHandler(Handler);
	UTerDialogueRunner* Runner = UTerDialogueRunner::CreateDialogueRunner(Instance);
	UTerDialogueScriptDataAsset* Script = NewObject<UTerDialogueScriptDataAsset>();
	Script->DialogueId = TEXT("Test.Legacy");
	Script->EntryNodeId = TEXT("Entry");
	Script->Nodes.Add(MakeFlowNode(TEXT("Entry"), ETerDialogueNodeType::Entry, TEXT("Action")));
	FTerDialogueNodeData& Action = Script->Nodes.Add_GetRef(MakeFlowNode(TEXT("Action"), ETerDialogueNodeType::Action, TEXT("End")));
	Action.ActionId = TEXT("Legacy");
	Action.ActionTimeoutSeconds = 0.1f;
	Script->Nodes.Add(MakeFlowNode(TEXT("End"), ETerDialogueNodeType::End));
	TestTrue(TEXT("Legacy Pending starts"), Runner->StartDialogue(Script, Context));
	const FGuid OldRequest = Handler->LastRequest;
	TestTrue(TEXT("Legacy dispatch exposes request ID"), OldRequest.IsValid());
	TestTrue(TEXT("Restart starts another dispatch"), Runner->StartDialogue(Script, Context));
	TestFalse(TEXT("Stale legacy completion cannot release new action"), Runner->CompleteAction(OldRequest, true, FText()));
	TestFalse(TEXT("ID-less asynchronous completion rejected"), Runner->CompletePendingAction(true, FText()));
	TestTrue(TEXT("Matching completion advances"), Runner->CompleteAction(Handler->LastRequest, true, FText()));
	TestEqual(TEXT("Completed matching action"), Runner->GetState(), ETerDialogueRunnerState::Completed);
	TestFalse(TEXT("Duplicate completion rejected"), Runner->CompleteAction(Handler->LastRequest, true, FText()));
	Runner->StartDialogue(Script, Context);
	++GFrameCounter;
	Instance->GetWorld()->GetTimerManager().Tick(0.01f);
	++GFrameCounter;
	Instance->GetWorld()->GetTimerManager().Tick(0.2f);
	TestEqual(TEXT("Legacy action has finite timeout"), Runner->GetState(), ETerDialogueRunnerState::Failed);
	Runner->StopDialogue();
	UWorld* World = Instance->GetWorld();
	Instance->Shutdown();
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDialogueStrictTextTest, "Ter.Dialogue.Hardening.StrictTextAndCaseSensitiveArguments",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerDialogueStrictTextTest::RunTest(const FString& Parameters)
{
	FText Resolved;
	const FName TableId(TEXT("/Game/__TerDialogueAutomation/ST_Strict.ST_Strict"));
	TestFalse(TEXT("Missing table is not a placeholder success"), FNKMTextRef(TableId, TEXT("Missing")).TryResolve(Resolved));
	UStringTable* Table = NewObject<UStringTable>();
	Table->GetMutableStringTable()->SetSourceString(TEXT("Text"), TEXT("{Name}/{name}"), FString());
	FStringTableRegistry::Get().RegisterStringTable(TableId, Table->GetMutableStringTable());
	TestFalse(TEXT("Missing key is not a placeholder success"), FNKMTextRef(TableId, TEXT("Missing")).TryResolve(Resolved));
	UTerDialogueContext* Context = NewObject<UTerDialogueContext>();
	UTerDialogueValueMapProvider* Provider = CreateTestProvider(Context);
	if (!Provider) { FStringTableRegistry::Get().UnregisterStringTable(TableId); return false; }
	Provider->SetText(TEXT("PlayerName"), FText::FromString(TEXT("Ari")));
	Context->RegisterProvider(TestProviderId, Provider);
	TArray<FTerDialogueFormatBinding> Bindings = {MakeBinding(TEXT("Name"), ENKMTextFormatArgumentType::Text, TEXT("PlayerName")), MakeBinding(TEXT("Name"), ENKMTextFormatArgumentType::Text, TEXT("PlayerName"))};
	Bindings[1].ArgumentName = TEXT("name");
	Bindings[1].ValueKey = TEXT("OtherName");
	Provider->SetText(TEXT("OtherName"), FText::FromString(TEXT("Bo")));
	TArray<FTerDialogueDiagnostic> Diagnostics;
	TestTrue(TEXT("Case-distinct names are independently bound"), Context->FormatTextReference(FNKMTextRef(TableId, TEXT("Text")), Bindings, Resolved, Diagnostics));
	TestEqual(TEXT("Both case-distinct arguments independently formatted"), Resolved.ToString(), FString(TEXT("Ari/Bo")));
	Bindings[1].ArgumentName = TEXT("NAME");
	TestFalse(TEXT("Wrong-case binding rejected"), Context->FormatTextReference(FNKMTextRef(TableId, TEXT("Text")), Bindings, Resolved, Diagnostics));
	FStringTableRegistry::Get().UnregisterStringTable(TableId);
	return true;
}
#endif
