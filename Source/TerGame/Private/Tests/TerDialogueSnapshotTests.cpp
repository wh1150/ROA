#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITORONLY_DATA

#include "Tests/TerDialogueSnapshotTestTypes.h"
#include "Tests/TerDialoguePresentationTestTypes.h"
#include "Dialogue/TerDialogueGameplayTags.h"
#include "Dialogue/TerDialogueScriptDataAsset.h"
#include "Dialogue/TerDialogueSettings.h"
#include "Dialogue/TerDialogueSpeakerDataAsset.h"
#include "UI/Tests/TerDialogueUITestPayload.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Internationalization/StringTable.h"
#include "Internationalization/StringTableCore.h"
#include "Internationalization/StringTableRegistry.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "NKMLocalizationSettings.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"
#include "UObject/SavePackage.h"
#include "UObject/Linker.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	const FName ProviderId(TEXT("SnapshotLocal"));
	FTerDialogueNodeData Flow(FName Id, ETerDialogueNodeType Type, FName Next = NAME_None)
	{
		FTerDialogueNodeData Node;
		Node.NodeId = Id; Node.Type = Type; Node.NextNodeId = Next;
		return Node;
	}

	// All disk writes/deletes are limited to a new GUID-scoped test folder, never project assets.
	struct FSnapshotFixture
	{
		FString Root = TEXT("/Game/__TerDialogueSnapshot_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
		FName TableId = FName(*(Root + TEXT("/ST_Test.ST_Test")));
		TStrongObjectPtr<UStringTable> Table;
		TStrongObjectPtr<UTerDialogueSpeakerDataAsset> Speaker;
		TStrongObjectPtr<UTerDialogueScriptDataAsset> Parent, Child, GrandChild;
		TStrongObjectPtr<UTerDialogueContext> Context;
		TStrongObjectPtr<UTerDialogueSnapshotTestProvider> Provider;
		TStrongObjectPtr<UTerDialogueRunner> Runner;
		TStrongObjectPtr<UTerDialogueSnapshotTestEvents> Events;
		TArray<FTerDialogueProviderRegistration> OriginalCatalog;
		TStrongObjectPtr<UGameInstance> Instance;
		FText Error;

		FSnapshotFixture(bool bWorld = false)
		{
			OriginalCatalog = GetDefault<UTerDialogueSettings>()->Providers;
			FTerDialogueProviderRegistration Registration;
			Registration.ProviderId = ProviderId; Registration.ProviderClass = UTerDialogueSnapshotTestProvider::StaticClass();
			GetMutableDefault<UTerDialogueSettings>()->Providers = {Registration};
			if (bWorld)
			{
				Instance.Reset(NewObject<UGameInstance>(GEngine));
				TGuardValue<FString> RootGuard(GetMutableDefault<UNKMLocalizationSettings>()->StringTableAssetRoot.Path, TEXT("/Game/__TerDialogueAutomationEmpty"));
				TGuardValue<TArray<FNKMTextBindingProfile>> ProfilesGuard(GetMutableDefault<UNKMLocalizationSettings>()->TextBindingProfiles, {});
				TGuardValue<TArray<FNKMStringTableAliasOverride>> AliasesGuard(GetMutableDefault<UNKMLocalizationSettings>()->TableAliasOverrides, {});
				Instance->InitializeStandalone();
			}
			Table.Reset(NewObject<UStringTable>());
			Table->GetMutableStringTable()->SetNamespace(TEXT("Ter.SnapshotTest"));
			Table->GetMutableStringTable()->SetSourceString(TEXT("Line"), TEXT("Hello {PlayerName}"), FString());
			Table->GetMutableStringTable()->SetSourceString(TEXT("Choice"), TEXT("Next"), FString());
			FStringTableRegistry::Get().RegisterStringTable(TableId, Table->GetMutableStringTable());
			Speaker.Reset(NewAsset<UTerDialogueSpeakerDataAsset>(TEXT("Speaker")));
			Speaker->SpeakerId = TEXT("Guide");
			Parent.Reset(NewScript(TEXT("Parent"))); Child.Reset(NewScript(TEXT("Child"))); GrandChild.Reset(NewScript(TEXT("GrandChild")));
			Parent->Nodes = {Flow(TEXT("Entry"), ETerDialogueNodeType::Entry, TEXT("Action")),
				Flow(TEXT("Action"), ETerDialogueNodeType::Action, TEXT("Line")), Line(TEXT("Line"), TEXT("Choice")), Choice(TEXT("Choice"), TEXT("Call")),
				Call(TEXT("Call"), Child.Get(), TEXT("After")), Line(TEXT("After"), TEXT("End")), Flow(TEXT("End"), ETerDialogueNodeType::End)};
			Parent->Nodes[1].ActionId = TEXT("Test.BeforeCheckpoint");
			Child->Nodes = {Flow(TEXT("Entry"), ETerDialogueNodeType::Entry, TEXT("Call")), Call(TEXT("Call"), GrandChild.Get(), TEXT("After")),
				Line(TEXT("After"), TEXT("Return")), Flow(TEXT("Return"), ETerDialogueNodeType::Return)};
			GrandChild->Nodes = {Flow(TEXT("Entry"), ETerDialogueNodeType::Entry, TEXT("Line")), Line(TEXT("Line"), TEXT("Choice")),
				Choice(TEXT("Choice"), TEXT("Return")), Flow(TEXT("Return"), ETerDialogueNodeType::Return)};
			GrandChild->Presentation.StyleTag = TerDialogueTags::Action_Request;
			Context.Reset(NewObject<UTerDialogueContext>(Instance.IsValid() ? static_cast<UObject*>(Instance.Get()) : GetTransientPackage()));
			Provider.Reset(NewObject<UTerDialogueSnapshotTestProvider>(Context.Get()));
			Provider->SetText(TEXT("PlayerName"), FText::FromString(TEXT("Ari")));
			Provider->SetInteger(TEXT("Count"), 9007199254740993LL);
			Provider->SetNumber(TEXT("Ratio"), 1.25);
			Provider->SetGender(TEXT("Gender"), ENKMTextGender::Feminine);
			Context->RegisterProvider(ProviderId, Provider.Get());
			Context->DialogueTags.AddTag(TerDialogueTags::Action_Request);
			Runner.Reset(NewObject<UTerDialogueRunner>(Context->GetOuter()));
			Events.Reset(NewObject<UTerDialogueSnapshotTestEvents>()); Events->Runner = Runner.Get();
			Runner->OnLineReady.AddDynamic(Events.Get(), &UTerDialogueSnapshotTestEvents::LineReady);
			Runner->OnDialogueFailed.AddDynamic(Events.Get(), &UTerDialogueSnapshotTestEvents::Failed);
			Context->SetActionHandler(Events.Get());
		}
		template<typename T> T* NewAsset(const TCHAR* Name)
		{
			UPackage* Package = CreatePackage(*(Root + TEXT("/") + Name));
			return NewObject<T>(Package, Name, RF_Public | RF_Standalone);
		}
		UTerDialogueScriptDataAsset* NewScript(const TCHAR* Name)
		{
			auto* Script = NewAsset<UTerDialogueScriptDataAsset>(Name);
			Script->DialogueId = Name; Script->EntryNodeId = TEXT("Entry"); Script->SpeakerAssets.Add(Speaker.Get());
			return Script;
		}
		FTerDialogueNodeData Line(FName Id, FName Next)
		{
			auto Node = Flow(Id, ETerDialogueNodeType::Line, Next);
			Node.SpeakerId = TEXT("Guide"); Node.TextId = Id; Node.ContentText = FNKMTextRef(TableId, TEXT("Line"));
			FTerDialogueFormatBinding Binding;
			Binding.ArgumentName = TEXT("PlayerName"); Binding.ValueKey = TEXT("PlayerName"); Binding.ProviderId = ProviderId;
			Node.FormatBindings = {Binding}; return Node;
		}
		FTerDialogueNodeData Choice(FName Id, FName Target)
		{
			auto Node = Flow(Id, ETerDialogueNodeType::Choice);
			FTerDialogueChoice Option;
			Option.ChoiceId = TEXT("Next"); Option.TextId = Id; Option.LabelText = FNKMTextRef(TableId, TEXT("Choice")); Option.TargetNodeId = Target;
			Node.Choices.Add(Option);
			Option.ChoiceId = TEXT("Alternate"); Option.TextId = FName(*(Id.ToString() + TEXT(".Alternate")));
			Node.Choices.Add(Option); return Node;
		}
		FTerDialogueNodeData Call(FName Id, UObject* Script, FName Next)
		{
			auto Node = Flow(Id, ETerDialogueNodeType::SubDialogue, Next); Node.SubDialogueAsset = FSoftObjectPath(Script); return Node;
		}
		bool SaveAssets()
		{
			for (UObject* Asset : TArray<UObject*>{Speaker.Get(), Parent.Get(), Child.Get(), GrandChild.Get()})
			{
				FSavePackageArgs Args; Args.TopLevelFlags = RF_Public | RF_Standalone; Args.SaveFlags = SAVE_NoError;
				const FString Filename = FPackageName::LongPackageNameToFilename(Asset->GetOutermost()->GetName(), FPackageName::GetAssetPackageExtension());
				if (!IFileManager::Get().MakeDirectory(*FPaths::GetPath(Filename), true) || !UPackage::SavePackage(Asset->GetOutermost(), Asset, *Filename, Args)) { return false; }
			}
			return true;
		}
		bool Start()
		{
			const bool bStarted = Runner->StartDialogue(Parent.Get(), Context.Get());
			Error = Events->LastError;
			return bStarted;
		}
		bool EnterNested()
		{
			return Start() && Runner->ContinueDialogue() && Runner->SelectChoice(TEXT("Next"));
		}
		void Tick(float Seconds) { ++GFrameCounter; Instance->GetWorld()->GetTimerManager().Tick(Seconds); }
		void ReleaseScripts() { Parent.Reset(); Child.Reset(); GrandChild.Reset(); Speaker.Reset(); CollectGarbage(RF_NoFlags); }
		~FSnapshotFixture()
		{
			Runner->StopDialogue(); Events->Runner = nullptr;
			// Cancelled requests can still hold package file handles until IO finishes.
			FlushAsyncLoading();
			for (const TCHAR* Name : {TEXT("Parent"), TEXT("Child"), TEXT("GrandChild"), TEXT("Speaker")})
			{
				if (UPackage* Package = FindPackage(nullptr, *(Root + TEXT("/") + Name))) { ResetLoaders(Package); }
			}
			FStringTableRegistry::Get().UnregisterStringTable(TableId);
			GetMutableDefault<UTerDialogueSettings>()->Providers = MoveTemp(OriginalCatalog);
			if (Instance.IsValid())
			{
				UWorld* World = Instance->GetWorld(); Instance->Shutdown(); GEngine->DestroyWorldContext(World); World->DestroyWorld(false);
			}
			const FString Directory = FPackageName::LongPackageNameToFilename(Root);
			if (Root.StartsWith(TEXT("/Game/__TerDialogueSnapshot_")) && FPaths::IsUnderDirectory(FPaths::ConvertRelativePathToFull(Directory), FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir())))
			{
				if (!IFileManager::Get().DeleteDirectory(*Directory, false, true))
				{ UE_LOG(LogTemp, Error, TEXT("Snapshot test fixture cleanup failed: %s (OS error %u)"), *Directory, FPlatformMisc::GetLastError()); }
			}
		}
	};

	bool Require(FAutomationTestBase& Test, bool bValue, const FText& Error)
	{
		return Test.TestTrue(*FString::Printf(TEXT("Operation succeeds: %s"), *Error.ToString()), bValue);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDialogueSnapshotRoundtrip, "Ter.Dialogue.Save.NestedFramesAndSerialization", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerDialogueSnapshotRoundtrip::RunTest(const FString& Parameters)
{
	FSnapshotFixture F;
	if (!TestTrue(TEXT("Persistent fixtures saved"), F.SaveAssets()) || !Require(*this, F.EnterNested(), F.Error)) { return false; }
	FTerDialogueSnapshot Snapshot;
	if (!Require(*this, F.Runner->CaptureSnapshot(Snapshot, F.Error), F.Error)) { return false; }
	const FGuid OriginalPresentation = F.Runner->GetCurrentPresentationId();
	TestEqual(TEXT("Three saved frames"), Snapshot.Frames.Num(), 3);
	TestEqual(TEXT("Nested caller return"), Snapshot.Frames[2].ReturnNodeId, FName(TEXT("After")));
	auto Save = TStrongObjectPtr<UTerDialogueSnapshotTestSave>(NewObject<UTerDialogueSnapshotTestSave>());
	Save->Snapshot = Snapshot;
	TArray<uint8> Bytes;
	TestTrue(TEXT("USaveGame serialized"), UGameplayStatics::SaveGameToMemory(Save.Get(), Bytes));
	auto Loaded = TStrongObjectPtr<UTerDialogueSnapshotTestSave>(Cast<UTerDialogueSnapshotTestSave>(UGameplayStatics::LoadGameFromMemory(Bytes)));
	if (!TestNotNull(TEXT("USaveGame deserialized"), Loaded.Get())) { return false; }
	Bytes.Reset();
	FMemoryWriter Writer(Bytes); FObjectAndNameAsStringProxyArchive WriteArchive(Writer, false); WriteArchive.ArIsSaveGame = true; Save->Serialize(WriteArchive);
	FMemoryReader Reader(Bytes); FObjectAndNameAsStringProxyArchive ReadArchive(Reader, false); ReadArchive.ArIsSaveGame = true;
	Loaded->Snapshot = FTerDialogueSnapshot(); Loaded->Serialize(ReadArchive);
	TestEqual(TEXT("Nested SaveGame properties survive filtering"), Loaded->Snapshot.LocalProviders[0].Values.Num(), 4);
	F.Provider->SetText(TEXT("PlayerName"), FText::FromString(TEXT("Wrong"))); F.Provider->SetInteger(TEXT("Count"), 1); F.Provider->SetNumber(TEXT("Ratio"), 0); F.Provider->SetGender(TEXT("Gender"), ENKMTextGender::Masculine);
	F.Context->DialogueTags.Reset();
	if (!Require(*this, F.Runner->RestoreSnapshot(Loaded->Snapshot, F.Context.Get(), F.Error), F.Error)) { return false; }
	TestEqual(TEXT("Restored text uses saved input"), F.Runner->GetCurrentLine().Content.ToString(), FString(TEXT("Hello Ari")));
	TestTrue(TEXT("Restore replaces presentation identity"), F.Runner->GetCurrentPresentationId() != OriginalPresentation);
	TestEqual(TEXT("Restore uses leaf script presentation"), F.Runner->GetCurrentLine().Presentation.StyleTag, F.GrandChild->Presentation.StyleTag);
	TestEqual(TEXT("Restore uses leaf dialogue identity"), F.Runner->GetCurrentLine().DialogueId, F.GrandChild->DialogueId);
	TestTrue(TEXT("Local tags restored"), F.Context->DialogueTags.HasTagExact(TerDialogueTags::Action_Request));
	FNKMTextFormatArgument Value;
	TestEqual(TEXT("int64 resolves"), F.Provider->ResolveDialogueArgument_Implementation(TEXT("Count"), ENKMTextFormatArgumentType::Integer, Value, F.Error), ETerDialogueResolveResult::Succeeded);
	TestEqual(TEXT("int64 precision preserved"), Value.IntegerValue, 9007199254740993LL);
	F.Provider->ResolveDialogueArgument_Implementation(TEXT("Ratio"), ENKMTextFormatArgumentType::Number, Value, F.Error); TestEqual(TEXT("double preserved"), Value.NumberValue, 1.25);
	F.Provider->ResolveDialogueArgument_Implementation(TEXT("Gender"), ENKMTextFormatArgumentType::Gender, Value, F.Error); TestEqual(TEXT("Gender preserved"), Value.GenderValue, ENKMTextGender::Feminine);
	TestEqual(TEXT("No prior Action replayed"), F.Events->ActionCount, 1);
	TestTrue(TEXT("Reach nested Choice"), F.Runner->ContinueDialogue());
	FTerDialogueSnapshot Choice;
	if (!Require(*this, F.Runner->CaptureSnapshot(Choice, F.Error), F.Error)) { return false; }
	F.Table->GetMutableStringTable()->SetSourceString(TEXT("Choice"), TEXT("Translated choice"), FString());
	F.Runner->StopDialogue();
	if (!Require(*this, F.Runner->RestoreSnapshot(Choice, F.Context.Get(), F.Error), F.Error)) { return false; }
	TestEqual(TEXT("Choice rebuilt from current table, not stored label"), F.Runner->GetCurrentChoices().Choices[0].Label.ToString(), FString(TEXT("Translated choice")));
	TestTrue(TEXT("Choose and return"), F.Runner->SelectChoice(TEXT("Next")));
	FTerDialogueSnapshot After;
	Require(*this, F.Runner->CaptureSnapshot(After, F.Error), F.Error); TestEqual(TEXT("Grandchild returns to child NEXT"), After.Frames.Num(), 2);
	TestEqual(TEXT("Child resumes exact After"), F.Runner->GetCurrentLine().NodeId, FName(TEXT("After")));
	F.Runner->ContinueDialogue(); Require(*this, F.Runner->CaptureSnapshot(After, F.Error), F.Error); TestEqual(TEXT("Child returns to root NEXT"), After.Frames.Num(), 1);
	F.Runner->ContinueDialogue(); TestEqual(TEXT("Restored root completes"), F.Runner->GetState(), ETerDialogueRunnerState::Completed);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDialogueSnapshotValidation, "Ter.Dialogue.Save.ValidationAndRollback", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerDialogueSnapshotValidation::RunTest(const FString& Parameters)
{
	FSnapshotFixture F;
	if (!F.SaveAssets() || !F.EnterNested()) { AddError(TEXT("Could not prepare snapshot fixture: ") + F.Events->LastError.ToString()); return false; }
	FTerDialogueSnapshot Good;
	if (!Require(*this, F.Runner->CaptureSnapshot(Good, F.Error), F.Error)) { return false; }
	const int32 Lines = F.Events->LineCount;
	auto Reject = [&](FTerDialogueSnapshot Bad, const TCHAR* Message)
	{
		TestFalse(Message, F.Runner->RestoreSnapshot(Bad, F.Context.Get(), F.Error));
		TestFalse(TEXT("Failure has actionable error"), F.Error.IsEmpty());
		TestEqual(TEXT("Live runner preserved"), F.Runner->GetState(), ETerDialogueRunnerState::WaitingForContinue);
		TestEqual(TEXT("No spurious presentation"), F.Events->LineCount, Lines);
		TestEqual(TEXT("No failure broadcast for rejected preflight"), F.Events->FailureCount, 0);
	};
	auto Bad = Good; Bad.Version = 999; Reject(Bad, TEXT("Future versions rejected"));
	Bad = Good; Bad.Frames.Last().RuntimeFingerprint = FString::ChrN(32, TCHAR('0')); Reject(Bad, TEXT("Graph revision mismatch rejected"));
	Bad = Good; Bad.Frames.Last().CurrentNodeId = TEXT("Deleted"); Reject(Bad, TEXT("Deleted node rejected"));
	Bad = Good; Bad.Frames.Last().ReturnNodeId = TEXT("Wrong"); Reject(Bad, TEXT("Invalid call stack rejected"));
	Bad = Good; Bad.Presentation = ETerDialogueSnapshotPresentation::Choice; Reject(Bad, TEXT("State/node mismatch rejected"));
	Bad = Good; Bad.RemainingDisplaySeconds = 1; Reject(Bad, TEXT("Manual line cannot store a timer"));
	Bad = Good; Bad.Frames[0].Script = FSoftObjectPath(TEXT("/Game/__MissingSnapshot.Script")); Reject(Bad, TEXT("Missing asset rejected before replacing session"));
	Bad = Good; Bad.LocalProviders[0].ProviderClass = FSoftClassPath(UTerDialogueValueMapProvider::StaticClass()); Reject(Bad, TEXT("Provider class change rejected"));
	Bad = Good; Bad.LocalProviders.Add(FTerDialogueSnapshotProvider(Bad.LocalProviders[0])); Reject(Bad, TEXT("Duplicate provider rejected"));
	Bad = Good; Bad.LocalProviders[0].Values.Add(FTerDialogueSnapshotValue(Bad.LocalProviders[0].Values[0])); Reject(Bad, TEXT("Duplicate value rejected"));
	Bad = Good; Bad.LocalProviders[0].Values[0].Type = static_cast<ENKMTextFormatArgumentType>(255); Reject(Bad, TEXT("Unknown local value type rejected"));
	F.Provider->SetText(TEXT("PlayerName"), FText::FromString(TEXT("Current"))); F.Context->DialogueTags.Reset();
	Bad = Good;
	Bad.LocalProviders[0].Values.RemoveAll([](const auto& Item) { return Item.Key == TEXT("PlayerName"); });
	Reject(Bad, TEXT("Formatting failure rejects restore"));
	FNKMTextFormatArgument Value;
	F.Provider->ResolveDialogueArgument_Implementation(TEXT("PlayerName"), ENKMTextFormatArgumentType::Text, Value, F.Error);
	TestEqual(TEXT("Temporary local values rolled back"), Value.TextValue.ToString(), FString(TEXT("Current")));
	TestTrue(TEXT("Temporary tags rolled back"), F.Context->DialogueTags.IsEmpty());
	F.Context->UnregisterProvider(ProviderId); Reject(Good, TEXT("Unregistered local provider rejected")); F.Context->RegisterProvider(ProviderId, F.Provider.Get());
	F.GrandChild->Nodes[1].MinimumDisplaySeconds = 1; Reject(Good, TEXT("Changed valid graph rejected")); F.GrandChild->Nodes[1].MinimumDisplaySeconds = 0;
	F.Events->bContinueOnLine = true;
	Require(*this, F.Runner->RestoreSnapshot(Good, F.Context.Get(), F.Error), F.Error);
	TestEqual(TEXT("Synchronous presentation callback safely advances"), F.Runner->GetState(), ETerDialogueRunnerState::WaitingForChoice);
	F.Events->bContinueOnLine = false;
	// Presentation cleanup may start a different session. It must see live, not staged snapshot inputs.
	TStrongObjectPtr<UTerDialoguePresentationController> Controller(NewObject<UTerDialoguePresentationController>());
	TStrongObjectPtr<UTerDialoguePresentationTestEvents> RestartEvents(NewObject<UTerDialoguePresentationTestEvents>());
	FTerDialoguePresentationOptions Options; Options.GraphemesPerSecond = 0; Options.bPlayVoice = false;
	Require(*this, Controller->BindRunner(F.Runner.Get(), Options, F.Error), F.Error);
	RestartEvents->Runner = F.Runner.Get(); RestartEvents->Context = F.Context.Get(); RestartEvents->RestartScript = F.Parent.Get();
	RestartEvents->bRestartOnClear = true;
	Controller->OnPresentationChanged.AddDynamic(RestartEvents.Get(), &UTerDialoguePresentationTestEvents::Changed);
	F.Provider->SetText(TEXT("PlayerName"), FText::FromString(TEXT("Live")));
	TestFalse(TEXT("Restore cleanup respects superseding Start"), F.Runner->RestoreSnapshot(Good, F.Context.Get(), F.Error));
	TestTrue(TEXT("Cleanup restarted session"), RestartEvents->bRestarted);
	TestEqual(TEXT("New session sees live input, not staged snapshot input"), F.Runner->GetCurrentLine().Content.ToString(), FString(TEXT("Hello Live")));
	FTerDialogueSnapshot NewSession;
	Require(*this, F.Runner->CaptureSnapshot(NewSession, F.Error), F.Error);
	TestEqual(TEXT("Superseding root keeps its own stack"), NewSession.Frames.Num(), 1);
	Controller->OnPresentationChanged.Clear(); Controller->Detach();
	F.Runner->StopDialogue();
	FTerDialogueSnapshot Untouched; Untouched.Version = 123;
	TestFalse(TEXT("Stopped cannot checkpoint"), F.Runner->CaptureSnapshot(Untouched, F.Error)); TestEqual(TEXT("Failed capture leaves output untouched"), Untouched.Version, 123);
	TStrongObjectPtr<UTerDialogueScriptDataAsset> Transient(DuplicateObject<UTerDialogueScriptDataAsset>(F.Parent.Get(), GetTransientPackage()));
	TestTrue(TEXT("Unsaved script can still be played"), F.Runner->StartDialogue(Transient.Get(), F.Context.Get()));
	TestFalse(TEXT("Unsaved script cannot be a persistent checkpoint"), F.Runner->CaptureSnapshot(Untouched, F.Error));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDialogueSnapshotTimer, "Ter.Dialogue.Save.TimerAndActionSafety", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerDialogueSnapshotTimer::RunTest(const FString& Parameters)
{
	FSnapshotFixture F(true);
	F.Parent->Nodes[2].AdvancePolicy = ETerDialogueAdvancePolicy::Timed; F.Parent->Nodes[2].MinimumDisplaySeconds = 1.0f;
	if (!F.SaveAssets() || !F.Start()) { AddError(TEXT("Could not start timer fixture: ") + F.Error.ToString()); return false; }
	F.Tick(0.01f); F.Tick(0.4f);
	FTerDialogueSnapshot Saved;
	if (!Require(*this, F.Runner->CaptureSnapshot(Saved, F.Error), F.Error)) { return false; }
	TestTrue(TEXT("Partial duration saved"), Saved.RemainingDisplaySeconds > 0.5f && Saved.RemainingDisplaySeconds < 0.7f);
	F.Runner->StopDialogue(); F.Tick(2.0f);
	Require(*this, F.Runner->RestoreSnapshot(Saved, F.Context.Get(), F.Error), F.Error);
	TestFalse(TEXT("Restored timed line blocks click"), F.Runner->ContinueDialogue());
	F.Tick(0.01f); F.Tick(0.2f); TestEqual(TEXT("Does not finish early"), F.Runner->GetState(), ETerDialogueRunnerState::WaitingForContinue);
	F.Tick(0.5f); TestEqual(TEXT("Uses remaining duration, not original duration"), F.Runner->GetState(), ETerDialogueRunnerState::WaitingForChoice);
	Saved.RemainingDisplaySeconds = 0;
	Require(*this, F.Runner->RestoreSnapshot(Saved, F.Context.Get(), F.Error), F.Error);
	TestEqual(TEXT("Expired line published before advance"), F.Runner->GetState(), ETerDialogueRunnerState::WaitingForContinue);
	F.Tick(0.01f); TestEqual(TEXT("Zero remainder advances next tick"), F.Runner->GetState(), ETerDialogueRunnerState::WaitingForChoice);
	F.Events->bPending = true; F.Start(); const FGuid Request = F.Runner->GetPendingActionRequestId();
	TestEqual(TEXT("Waits for Action"), F.Runner->GetState(), ETerDialogueRunnerState::WaitingForAction);
	FTerDialogueSnapshot Unchanged;
	TestFalse(TEXT("In-flight Action cannot checkpoint"), F.Runner->CaptureSnapshot(Unchanged, F.Error));
	Require(*this, F.Runner->RestoreSnapshot(Saved, F.Context.Get(), F.Error), F.Error);
	TestFalse(TEXT("Old Action completion cannot advance restored session"), F.Runner->CompleteAction(Request, true, FText()));
	F.Runner->StopDialogue(); F.ReleaseScripts();
	return true;
}

class FTerSnapshotAsyncLoad : public IAutomationLatentCommand
{
public:
	FTerSnapshotAsyncLoad(FAutomationTestBase* InTest, TSharedPtr<FSnapshotFixture> InFixture, FTerDialogueSnapshot InSnapshot)
		: Test(InTest), Fixture(MoveTemp(InFixture)), Snapshot(MoveTemp(InSnapshot)), Started(FPlatformTime::Seconds()) {}
	virtual bool Update() override
	{
		if (bCheckingCancellation)
		{
			if (++CancelledTicks < 3) { return false; }
			Test->TestEqual(TEXT("Cancelled restore remains stopped after callback ticks"), Fixture->Runner->GetState(), ETerDialogueRunnerState::Stopped);
			Test->TestEqual(TEXT("Cancelled load emits no extra Line"), Fixture->Events->LineCount, LinesBeforeCancellation);
			Test->TestEqual(TEXT("Cancelled load emits no failure"), Fixture->Events->FailureCount, 0);
			// The automation framework can retain the command after its test finishes.
			Fixture.Reset();
			return true;
		}
		if (Fixture->Runner->GetState() == ETerDialogueRunnerState::Loading)
		{
			if (FPlatformTime::Seconds() - Started < 30) { return false; }
			Test->AddError(TEXT("Snapshot async restore timed out")); Fixture.Reset(); return true;
		}
		Test->TestEqual(TEXT("Async restore reaches saved Line"), Fixture->Runner->GetState(), ETerDialogueRunnerState::WaitingForContinue);
		FTerDialogueSnapshot Actual;
		Require(*Test, Fixture->Runner->CaptureSnapshot(Actual, Fixture->Error), Fixture->Error);
		Test->TestEqual(TEXT("Disk reload preserves fingerprint and three frames"), Actual.Frames.Num(), 3);
		Test->TestEqual(TEXT("Async restore does not replay Action"), Fixture->Events->ActionCount, 1);
		Fixture->Runner->StopDialogue(); Fixture->ReleaseScripts();
		LinesBeforeCancellation = Fixture->Events->LineCount;
		Require(*Test, Fixture->Runner->RestoreSnapshot(Snapshot, Fixture->Context.Get(), Fixture->Error), Fixture->Error);
		Fixture->Runner->StopDialogue();
		bCheckingCancellation = true;
		return false;
	}
private:
	FAutomationTestBase* Test;
	TSharedPtr<FSnapshotFixture> Fixture;
	FTerDialogueSnapshot Snapshot;
	double Started;
	bool bCheckingCancellation = false;
	int32 CancelledTicks = 0;
	int32 LinesBeforeCancellation = 0;
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDialogueSnapshotAsync, "Ter.Dialogue.Save.AsyncDiskReload", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerDialogueSnapshotAsync::RunTest(const FString& Parameters)
{
	auto F = MakeShared<FSnapshotFixture>();
	if (!F->SaveAssets() || !F->EnterNested()) { AddError(TEXT("Could not create async snapshot fixtures: ") + F->Events->LastError.ToString()); return false; }
	FTerDialogueSnapshot Saved;
	if (!Require(*this, F->Runner->CaptureSnapshot(Saved, F->Error), F->Error)) { return false; }
	F->Runner->StopDialogue(); F->ReleaseScripts();
	for (const auto& Frame : Saved.Frames) { if (!TestNull(TEXT("Saved script really unloaded"), Frame.Script.ResolveObject())) { return false; } }
	if (!Require(*this, F->Runner->RestoreSnapshot(Saved, F->Context.Get(), F->Error), F->Error)) { return false; }
	TestEqual(TEXT("Restore accepts async load"), F->Runner->GetState(), ETerDialogueRunnerState::Loading);
	TestFalse(TEXT("Loading cannot checkpoint"), F->Runner->CaptureSnapshot(Saved, F->Error));
	ADD_LATENT_AUTOMATION_COMMAND(FTerSnapshotAsyncLoad(this, F, Saved));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDialogueHiddenSnapshot, "Ter.Dialogue.Save.HiddenTimedLineVisibility", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerDialogueHiddenSnapshot::RunTest(const FString&)
{
	FSnapshotFixture F(true);
	auto Hide = Flow(TEXT("Hide"), ETerDialogueNodeType::SetUIVisibility, TEXT("Line")); Hide.bUIVisible = false;
	auto Show = Flow(TEXT("Show"), ETerDialogueNodeType::SetUIVisibility, TEXT("End")); Show.bUIVisible = true;
	auto Line = F.Line(TEXT("Line"), TEXT("Show")); Line.AdvancePolicy = ETerDialogueAdvancePolicy::Timed; Line.MinimumDisplaySeconds = 1.f;
	F.Parent->Nodes = {Flow(TEXT("Entry"), ETerDialogueNodeType::Entry, TEXT("Hide")), Hide, Line, Show, Flow(TEXT("End"), ETerDialogueNodeType::End)};
	if (!F.SaveAssets() || !F.Start()) { AddError(F.Error.ToString()); return false; }
	F.Tick(.01f); F.Tick(.2f);
	FTerDialogueSnapshot Snapshot;
	if (!Require(*this, F.Runner->CaptureSnapshot(Snapshot, F.Error), F.Error)) { return false; }
	TestFalse(TEXT("Hidden frame saved"), Snapshot.Frames.Last().bUIVisible);
	F.Runner->StopDialogue();
	if (!Require(*this, F.Runner->RestoreSnapshot(Snapshot, F.Context.Get(), F.Error), F.Error)) { return false; }
	TestFalse(TEXT("Restore preserves hidden UI"), F.Runner->IsUIVisible());
	TestFalse(TEXT("Restored hidden timed line rejects click"), F.Runner->ContinueDialogue());
	F.Tick(.01f); F.Tick(.9f);
	TestEqual(TEXT("Restored hidden line resumes through Show and End"), F.Runner->GetState(), ETerDialogueRunnerState::Completed);
	Snapshot.Version = 1;
	TestFalse(TEXT("Old visibility-free checkpoint explicitly rejected"), F.Runner->RestoreSnapshot(Snapshot, F.Context.Get(), F.Error));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerDialogueResultSnapshotTest, "Ter.Dialogue.Results.CheckpointTypedResultRoundTrip",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerDialogueResultSnapshotTest::RunTest(const FString&)
{
	FSnapshotFixture F(true);
	TGuardValue<TArray<FTerDialogueActionSchema>> Schemas(GetMutableDefault<UTerDialogueSettings>()->ActionSchemas, {});
	FTerDialogueActionSchema Schema; Schema.ActionTag = TerDialogueTags::Action_Request;
	Schema.DefaultResultPayload.InitializeAs<FTerDialogueUITestQTEResult>();
	GetMutableDefault<UTerDialogueSettings>()->ActionSchemas.Add(Schema);
	auto& Action = F.Parent->Nodes[1]; Action.ActionId = NAME_None; Action.ActionTag = Schema.ActionTag;
	Action.ActionWaitPolicy = ETerDialogueActionWaitPolicy::WaitForCompletion; Action.ResultKey = TEXT("QTE");
	FTerDialogueActionRequest Request;
	auto Listener = UGameplayMessageSubsystem::Get(F.Instance.Get()).RegisterListener<FTerDialogueActionRequest>(Schema.ActionTag,
		[&](FGameplayTag, const FTerDialogueActionRequest& R) { Request = R; });
	if (!TestTrue(TEXT("Persistent fixtures saved"), F.SaveAssets()) || !TestTrue(TEXT("Start waiting Action"), F.Start())) { Listener.Unregister(); return false; }
	FTerDialogueSnapshot Snapshot;
	TestFalse(TEXT("In-flight QTE cannot be checkpointed"), F.Runner->CaptureSnapshot(Snapshot, F.Error));
	FTerDialogueActionCompletion C; C.RequestId = Request.RequestId; C.PayloadVersion = 1; C.Payload = Schema.DefaultResultPayload;
	C.Payload.GetMutable<FTerDialogueUITestQTEResult>().Score = 95;
	TestTrue(TEXT("Completed result advances to safe Line"), F.Runner->CompleteActionWithResult(C));
	if (!TestTrue(TEXT("Capture completed result"), F.Runner->CaptureSnapshot(Snapshot, F.Error))) { Listener.Unregister(); return false; }
	TestEqual(TEXT("Result snapshot version"), Snapshot.Version, 3);
	TStrongObjectPtr<UTerDialogueSnapshotTestSave> Save(NewObject<UTerDialogueSnapshotTestSave>());
	Save->Snapshot = Snapshot;
	TArray<uint8> Bytes;
	FMemoryWriter Writer(Bytes); FObjectAndNameAsStringProxyArchive WriteArchive(Writer, false); WriteArchive.ArIsSaveGame = true; Save->Serialize(WriteArchive);
	TStrongObjectPtr<UTerDialogueSnapshotTestSave> Loaded(NewObject<UTerDialogueSnapshotTestSave>());
	FMemoryReader Reader(Bytes); FObjectAndNameAsStringProxyArchive ReadArchive(Reader, false); ReadArchive.ArIsSaveGame = true; Loaded->Serialize(ReadArchive);
	F.Runner->StopDialogue();
	TestTrue(TEXT("Restore typed result at safe checkpoint"), F.Runner->RestoreSnapshot(Loaded->Snapshot, F.Context.Get(), F.Error));
	FTerDialogueStoredActionResult Result;
	if (TestTrue(TEXT("Restored slot exists"), F.Runner->GetActionResult(TEXT("QTE"), Result)) && TestTrue(TEXT("Restored typed payload exists"), Result.Payload.IsValid()))
	{ TestEqual(TEXT("Score survives SaveGame filtering without field flags"), Result.Payload.Get<FTerDialogueUITestQTEResult>().Score, 95); }
	auto Bad = Loaded->Snapshot; Bad.Frames[0].Results[TEXT("QTE")].PayloadVersion = 99;
	TestFalse(TEXT("Mismatched result schema rejects restore"), F.Runner->RestoreSnapshot(Bad, F.Context.Get(), F.Error));
	Bad = Loaded->Snapshot; Bad.Version = 2;
	TestFalse(TEXT("Older checkpoints cannot contain new result state"), F.Runner->RestoreSnapshot(Bad, F.Context.Get(), F.Error));
	Listener.Unregister(); return true;
}

#endif
