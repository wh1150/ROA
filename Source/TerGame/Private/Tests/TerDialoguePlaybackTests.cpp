#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITORONLY_DATA

#include "Dialogue/TerDialoguePlaybackSubsystem.h"
#include "Dialogue/TerDialogueGameplayTags.h"
#include "Dialogue/TerDialogueScriptDataAsset.h"
#include "Dialogue/TerDialogueSpeakerDataAsset.h"
#include "Dialogue/TerDialogueSettings.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Internationalization/StringTable.h"
#include "Internationalization/StringTableCore.h"
#include "Internationalization/StringTableRegistry.h"
#include "Misc/AutomationTest.h"
#include "NKMLocalizationSettings.h"
#include "UObject/StrongObjectPtr.h"
#include "TerDialogueReceiverTestObject.h"
#include "UI/Tests/TerDialogueUITestPayload.h"
#include <limits>

namespace TerDialoguePlaybackTests
{
	FTerDialogueNodeData Flow(FName Id, ETerDialogueNodeType Type, FName Next = NAME_None)
	{ FTerDialogueNodeData Node; Node.NodeId = Id; Node.Type = Type; Node.NextNodeId = Next; return Node; }
	struct FFixture
	{
		TStrongObjectPtr<UGameInstance> Instance;
		TStrongObjectPtr<UTerDialogueScriptDataAsset> Script;
		TStrongObjectPtr<UTerDialoguePlaybackPolicy> Policy;
		UTerDialoguePlaybackSubsystem* Manager = nullptr;
		FFixture()
		{
			Instance.Reset(NewObject<UGameInstance>(GEngine));
			TGuardValue<FString> Root(GetMutableDefault<UNKMLocalizationSettings>()->StringTableAssetRoot.Path, TEXT("/Game/__TerPlaybackAutomationEmpty"));
			TGuardValue<TArray<FNKMTextBindingProfile>> Profiles(GetMutableDefault<UNKMLocalizationSettings>()->TextBindingProfiles, {});
			TGuardValue<TArray<FNKMStringTableAliasOverride>> Aliases(GetMutableDefault<UNKMLocalizationSettings>()->TableAliasOverrides, {});
			Instance->InitializeStandalone();
			Manager = Instance->GetWorld()->GetSubsystem<UTerDialoguePlaybackSubsystem>();
			if (Manager) { Manager->OnWorldBeginPlay(*Instance->GetWorld()); }
			Policy.Reset(NewObject<UTerDialoguePlaybackPolicy>()); Policy->bShowUI = false;
			Script.Reset(NewObject<UTerDialogueScriptDataAsset>());
			Script->DialogueId = TEXT("PlaybackTest"); Script->EntryNodeId = TEXT("Entry");
			FTerDialogueNodeData Entry; Entry.NodeId = TEXT("Entry"); Entry.Type = ETerDialogueNodeType::Entry; Entry.NextNodeId = TEXT("End");
			FTerDialogueNodeData End; End.NodeId = TEXT("End"); End.Type = ETerDialogueNodeType::End;
			Script->Nodes = {Entry, End};
		}
		~FFixture()
		{
			UWorld* World = Instance->GetWorld();
			if (Manager) { Manager->OnWorldEndPlay(*World); }
			Instance->Shutdown();
			GEngine->DestroyWorldContext(World); World->DestroyWorld(false);
		}
		FTerDialoguePlayRequest Request() const
		{
			FTerDialoguePlayRequest Result; Result.World = Instance->GetWorld(); Result.RequestId = FGuid::NewGuid();
			Result.Script = Script.Get(); Result.Policy = Policy.Get(); return Result;
		}
		void Tick(float Seconds = .1f)
		{
			++GFrameCounter;
			Instance->GetWorld()->TimeSeconds += Seconds;
			Instance->GetWorld()->GetTimerManager().Tick(Seconds);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerPlaybackParallelTimersTest, "Ter.Dialogue.Playback.ParallelJoinMergeTimersAndNestedGroups",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerPlaybackParallelTimersTest::RunTest(const FString&)
{
	using namespace TerDialoguePlaybackTests; FFixture F;
	if (!TestNotNull(TEXT("Subsystem exists"), F.Manager)) { return false; }
	auto Fork = Flow(TEXT("Fork"), ETerDialogueNodeType::Fork); Fork.ParallelTargets = {TEXT("A"), TEXT("B")}; Fork.JoinNodeId = TEXT("Join");
	auto A = Flow(TEXT("A"), ETerDialogueNodeType::Delay, TEXT("Join")); A.DelaySeconds = .2f;
	auto B = A; B.NodeId = TEXT("B"); B.DelaySeconds = .5f;
	F.Script->Nodes = {Flow(TEXT("Entry"), ETerDialogueNodeType::Entry, TEXT("Fork")), Fork, A, B,
		Flow(TEXT("Join"), ETerDialogueNodeType::Join, TEXT("End")), Flow(TEXT("End"), ETerDialogueNodeType::End)};
	TStrongObjectPtr<UTerDialoguePlaybackSession> Session(F.Manager->PlayDialogue(F.Request())); F.Tick(.01f);
	TestEqual(TEXT("Parent waits for independent lane timers"), Session->Runner->GetState(), ETerDialogueRunnerState::WaitingForJoin);
	FTerDialogueSnapshot Snapshot; FText Error;
	TestFalse(TEXT("Active group is not checkpointable"), Session->Runner->CaptureSnapshot(Snapshot, Error));
	F.Tick(.3f); TestEqual(TEXT("First completion does not release AND"), Session->State, ETerDialoguePlaybackState::Running);
	F.Tick(.3f); TestEqual(TEXT("All lanes release AND"), Session->State, ETerDialoguePlaybackState::Completed);
	F.Script->Nodes[4].Type = ETerDialogueNodeType::Merge;
	Session.Reset(F.Manager->PlayDialogue(F.Request())); F.Tick(.01f); F.Tick(.3f);
	TestEqual(TEXT("First lane releases OR"), Session->State, ETerDialoguePlaybackState::Completed);
	F.Tick(1.f); TestEqual(TEXT("Cancelled timer cannot revive parent"), Session->Runner->GetState(), ETerDialogueRunnerState::Completed);
	F.Script->Nodes[4].Type = ETerDialogueNodeType::Join;
	Session.Reset(F.Manager->PlayDialogue(F.Request())); F.Tick(.01f);
	F.Manager->StopDialogue(Session->RequestId); F.Tick(1.f);
	TestEqual(TEXT("Stop cancels all child timers"), Session->Runner->GetState(), ETerDialogueRunnerState::Stopped);
	// A nested group is one lane from the outer group's point of view.
	auto Nested = Fork; Nested.NodeId = TEXT("Nested"); Nested.ParallelTargets = {TEXT("C"), TEXT("D")}; Nested.JoinNodeId = TEXT("InnerJoin");
	F.Script->Nodes[1].ParallelTargets[0] = Nested.NodeId;
	F.Script->Nodes.RemoveAt(2);
	auto C = A; C.NodeId = TEXT("C"); C.NextNodeId = TEXT("InnerJoin");
	auto D = C; D.NodeId = TEXT("D"); D.DelaySeconds = .4f;
	F.Script->Nodes.Append({Nested, C, D, Flow(TEXT("InnerJoin"), ETerDialogueNodeType::Join, TEXT("Join"))});
	Session.Reset(F.Manager->PlayDialogue(F.Request())); F.Tick(.01f); F.Tick(.3f);
	TestEqual(TEXT("Nested lane does not finish early"), Session->State, ETerDialoguePlaybackState::Running);
	F.Tick(.3f); TestEqual(TEXT("Nested and outer groups complete"), Session->State, ETerDialoguePlaybackState::Completed);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerPlaybackParallelActionsTest, "Ter.Dialogue.Playback.ParallelReceiverCorrelationCancellationAndFailure",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerPlaybackParallelActionsTest::RunTest(const FString&)
{
	using namespace TerDialoguePlaybackTests; FFixture F;
	if (!TestNotNull(TEXT("Subsystem exists"), F.Manager)) { return false; }
	TStrongObjectPtr<UTerDialogueReceiverTestObject> Receiver(NewObject<UTerDialogueReceiverTestObject>(F.Instance.Get()));
	FGameplayTagContainer Tags; Tags.AddTag(TerDialogueTags::Action_Request);
	F.Manager->RegisterReadyReceiver(Receiver.Get(), nullptr, Tags);
	auto Fork = Flow(TEXT("Fork"), ETerDialogueNodeType::Parallel); Fork.ParallelTargets = {TEXT("A"), TEXT("B")}; Fork.JoinNodeId = TEXT("Join");
	auto A = Flow(TEXT("A"), ETerDialogueNodeType::Action, TEXT("Join"));
	A.ActionTag = TerDialogueTags::Action_Request; A.ActionWaitPolicy = ETerDialogueActionWaitPolicy::WaitForCompletion; A.ActionTimeoutSeconds = .5f;
	auto B = A; B.NodeId = TEXT("B");
	F.Script->Nodes = {Flow(TEXT("Entry"), ETerDialogueNodeType::Entry, TEXT("Fork")), Fork, A, B,
		Flow(TEXT("Join"), ETerDialogueNodeType::Join, TEXT("End")), Flow(TEXT("End"), ETerDialogueNodeType::End)};
	TArray<FTerDialogueActionRequest> Requests;
	auto Listener = UGameplayMessageSubsystem::Get(F.Instance.Get()).RegisterListener<FTerDialogueActionRequest>(A.ActionTag,
		[&](FGameplayTag, const FTerDialogueActionRequest& Request) { Requests.Add(Request); });
	TStrongObjectPtr<UTerDialoguePlaybackSession> Session(F.Manager->PlayDialogue(F.Request())); F.Tick(.01f);
	if (!TestEqual(TEXT("Both actions dispatched before either completes"), Requests.Num(), 2)) { Listener.Unregister(); return false; }
	TestTrue(TEXT("Lanes have distinct runners"), Requests[0].Runner != Requests[1].Runner);
	TestTrue(TEXT("Lanes have distinct request IDs"), Requests[0].RequestId != Requests[1].RequestId);
	TestFalse(TEXT("Wrong runner rejects completion"), Requests[0].Runner->CompleteMessageAction(Requests[1].RequestId, true, FText()));
	TestTrue(TEXT("Manager completes matching second lane"), F.Manager->CompleteReceiverAction(Session->RequestId, Requests[1].RequestId, Receiver.Get(), true, FText()));
	TestEqual(TEXT("AND still running"), Session->State, ETerDialoguePlaybackState::Running);
	TestTrue(TEXT("Manager completes first lane"), F.Manager->CompleteReceiverAction(Session->RequestId, Requests[0].RequestId, Receiver.Get(), true, FText()));
	TestEqual(TEXT("AND completes once"), Session->State, ETerDialoguePlaybackState::Completed);
	TestFalse(TEXT("Retired completion rejected"), F.Manager->CompleteReceiverAction(Session->RequestId, Requests[0].RequestId, Receiver.Get(), true, FText()));
	F.Script->Nodes[4].Type = ETerDialogueNodeType::Merge; Requests.Reset();
	Session.Reset(F.Manager->PlayDialogue(F.Request())); F.Tick(.01f);
	F.Manager->CompleteReceiverAction(Session->RequestId, Requests[0].RequestId, Receiver.Get(), true, FText());
	TestEqual(TEXT("Merge cancels outstanding receiver action exactly once"), Receiver->CancelCount, 1);
	TestEqual(TEXT("Losing runner stopped"), Requests[1].Runner->GetState(), ETerDialogueRunnerState::Stopped);
	TestFalse(TEXT("Cancelled action cannot acknowledge late"), Requests[1].Runner->CompleteMessageAction(Requests[1].RequestId, true, FText()));
	F.Script->Nodes[4].Type = ETerDialogueNodeType::Join; Requests.Reset();
	Session.Reset(F.Manager->PlayDialogue(F.Request())); F.Tick(.01f); F.Tick(.6f);
	TestEqual(TEXT("Timeout fails entire group"), Session->State, ETerDialoguePlaybackState::Failed);
	TestEqual(TEXT("Timeout cancels failed and sibling requests"), Receiver->CancelCount, 3);
	F.Tick(1.f); TestEqual(TEXT("No stale timeout restarts group"), Session->Runner->GetState(), ETerDialogueRunnerState::Failed);
	// Even a synchronous winning lane must not prevent the other output from dispatching.
	F.Script->Nodes[4].Type = ETerDialogueNodeType::Merge;
	F.Script->Nodes[2].Type = ETerDialogueNodeType::Delay; F.Script->Nodes[2].DelaySeconds = 0.f;
	Requests.Reset(); Session.Reset(F.Manager->PlayDialogue(F.Request())); F.Tick(.01f);
	TestEqual(TEXT("Later lane still dispatched after synchronous winner"), Requests.Num(), 1);
	TestEqual(TEXT("Synchronous winner completes group"), Session->State, ETerDialoguePlaybackState::Completed);
	TestEqual(TEXT("Later waiting lane cancelled"), Receiver->CancelCount, 4);
	Listener.Unregister(); return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerPlaybackParallelSubDialogueTest, "Ter.Dialogue.Playback.ParallelSubDialogueBranchAndCancellationReentry",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerPlaybackParallelSubDialogueTest::RunTest(const FString&)
{
	using namespace TerDialoguePlaybackTests; FFixture F;
	TStrongObjectPtr<UTerDialogueRunner> Runner(UTerDialogueRunner::CreateDialogueRunner(F.Instance.Get()));
	TStrongObjectPtr<UTerDialogueContext> Context(NewObject<UTerDialogueContext>(F.Instance.Get()));
	TStrongObjectPtr<UTerDialogueScriptDataAsset> Child(NewObject<UTerDialogueScriptDataAsset>());
	Child->DialogueId = TEXT("ParallelChild"); Child->EntryNodeId = TEXT("Entry");
	auto Pause = Flow(TEXT("Pause"), ETerDialogueNodeType::Delay, TEXT("Return")); Pause.DelaySeconds = .2f;
	Child->Nodes = {Flow(TEXT("Entry"), ETerDialogueNodeType::Entry, TEXT("Pause")), Pause, Flow(TEXT("Return"), ETerDialogueNodeType::Return)};
	auto Fork = Flow(TEXT("Fork"), ETerDialogueNodeType::Fork); Fork.ParallelTargets = {TEXT("Branch"), TEXT("Other")}; Fork.JoinNodeId = TEXT("Join");
	auto Branch = Flow(TEXT("Branch"), ETerDialogueNodeType::Branch); Branch.DefaultNodeId = TEXT("Call");
	FTerDialogueBranchCase Case; Case.CaseId = TEXT("Pass"); Case.TargetNodeId = TEXT("Call");
	Case.Condition.Source = ETerDialogueConditionSource::DialogueContextTags; Case.Condition.TypeTag = TerDialogueTags::Condition_GameplayTag;
	Case.Condition.ValueTag = TerDialogueTags::Emotion_Happy; Branch.BranchCases = {Case};
	Context->DialogueTags.AddTag(TerDialogueTags::Emotion_Happy);
	auto Call = Flow(TEXT("Call"), ETerDialogueNodeType::SubDialogue, TEXT("Jump")); Call.SubDialogueAsset = FSoftObjectPath(Child.Get());
	auto Jump = Flow(TEXT("Jump"), ETerDialogueNodeType::Jump); Jump.JumpTargetNodeId = TEXT("Join");
	auto Other = Pause; Other.NodeId = TEXT("Other"); Other.NextNodeId = TEXT("Join"); Other.DelaySeconds = .5f;
	F.Script->Nodes = {Flow(TEXT("Entry"), ETerDialogueNodeType::Entry, TEXT("Fork")), Fork, Branch, Call, Jump, Other,
		Flow(TEXT("Join"), ETerDialogueNodeType::Join, TEXT("End")), Flow(TEXT("End"), ETerDialogueNodeType::End)};
	TestTrue(TEXT("SubDialogue and Branch lanes start"), Runner->StartDialogue(F.Script.Get(), Context.Get()));
	F.Tick(.01f); // Standalone start occurred before this world's first timer tick.
	F.Tick(.3f); TestEqual(TEXT("Child Return completes only its own lane"), Runner->GetState(), ETerDialogueRunnerState::WaitingForJoin);
	F.Tick(.3f); TestEqual(TEXT("Other lane releases parent"), Runner->GetState(), ETerDialogueRunnerState::Completed);
	// A hidden child presentation cannot publish into a shared dialogue view.
	Child->Nodes[1].Type = ETerDialogueNodeType::SetUIVisibility; Child->Nodes[1].bUIVisible = false;
	TestFalse(TEXT("Presentation node in loaded SubDialogue fails the group"), Runner->StartDialogue(F.Script.Get(), Context.Get()));
	TestEqual(TEXT("Forbidden child UI produces terminal failure"), Runner->GetState(), ETerDialogueRunnerState::Failed);
	// Cancellation can synchronously replace the root session; old cleanup must not erase it.
	TStrongObjectPtr<UTerDialogueScriptDataAsset> Replacement(NewObject<UTerDialogueScriptDataAsset>());
	Replacement->DialogueId = TEXT("Replacement"); Replacement->EntryNodeId = TEXT("Entry");
	auto ReplacementDelay = Pause; ReplacementDelay.NodeId = TEXT("ReplacementDelay"); ReplacementDelay.NextNodeId = TEXT("End"); ReplacementDelay.DelaySeconds = 2.f;
	Replacement->Nodes = {Flow(TEXT("Entry"), ETerDialogueNodeType::Entry, TEXT("ReplacementDelay")), ReplacementDelay, Flow(TEXT("End"), ETerDialogueNodeType::End)};
	auto Action = Flow(TEXT("Action"), ETerDialogueNodeType::Action, TEXT("Join")); Action.ActionTag = TerDialogueTags::Action_Request;
	Action.ActionWaitPolicy = ETerDialogueActionWaitPolicy::WaitForCompletion;
	F.Script->Nodes = {Flow(TEXT("Entry"), ETerDialogueNodeType::Entry, TEXT("Fork")), Fork, Action, Other,
		Flow(TEXT("Join"), ETerDialogueNodeType::Join, TEXT("End")), Flow(TEXT("End"), ETerDialogueNodeType::End)};
	F.Script->Nodes[1].ParallelTargets[0] = TEXT("Action");
	bool bReplaced = false;
	Runner->OnMessageActionCancelled.AddLambda([&](FGuid)
	{ if (!bReplaced) { bReplaced = true; Runner->StartDialogue(Replacement.Get(), Context.Get()); } });
	TestTrue(TEXT("Waiting action lane starts"), Runner->StartDialogue(F.Script.Get(), Context.Get()));
	Runner->StopDialogue();
	TestTrue(TEXT("Cancellation callback replaced session"), bReplaced);
	TestEqual(TEXT("Old Stop preserves replacement delay"), Runner->GetState(), ETerDialogueRunnerState::WaitingForDelay);
	F.Tick(.7f); TestEqual(TEXT("Old sibling timer cannot complete replacement"), Runner->GetState(), ETerDialogueRunnerState::WaitingForDelay);
	F.Tick(1.4f); TestEqual(TEXT("Replacement uses its own deadline"), Runner->GetState(), ETerDialogueRunnerState::Completed);
	Runner->OnMessageActionCancelled.Clear(); return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerPlaybackParallelBudgetTest, "Ter.Dialogue.Playback.ParallelSessionBudgetAndReuse",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerPlaybackParallelBudgetTest::RunTest(const FString&)
{
	using namespace TerDialoguePlaybackTests; FFixture F;
	F.Script->Nodes = {Flow(TEXT("Entry"), ETerDialogueNodeType::Entry, TEXT("Fork0")), Flow(TEXT("End"), ETerDialogueNodeType::End)};
	for (int32 Level = 0; Level < 5; ++Level)
	{
		const FName ForkId(*FString::Printf(TEXT("Fork%d"), Level)), JoinId(*FString::Printf(TEXT("Join%d"), Level));
		auto Fork = Flow(ForkId, ETerDialogueNodeType::Fork); Fork.JoinNodeId = JoinId;
		for (int32 Index = 0; Index < 16; ++Index)
		{
			if (Index == 0 && Level < 4) { Fork.ParallelTargets.Add(FName(*FString::Printf(TEXT("Fork%d"), Level + 1))); continue; }
			const FName Id(*FString::Printf(TEXT("Delay%d_%d"), Level, Index));
			auto Delay = Flow(Id, ETerDialogueNodeType::Delay, JoinId); Delay.DelaySeconds = 10.f;
			F.Script->Nodes.Add(Delay); Fork.ParallelTargets.Add(Id);
		}
		F.Script->Nodes.Add(Fork);
		F.Script->Nodes.Add(Flow(JoinId, ETerDialogueNodeType::Join, Level == 0 ? FName(TEXT("End")) : FName(*FString::Printf(TEXT("Join%d"), Level - 1))));
	}
	FText Error; TestTrue(TEXT("Budget fixture is structurally valid"), F.Script->ValidateDialogue(Error));
	TStrongObjectPtr<UTerDialogueRunner> Runner(UTerDialogueRunner::CreateDialogueRunner(F.Instance.Get()));
	TStrongObjectPtr<UTerDialogueContext> Context(NewObject<UTerDialogueContext>(F.Instance.Get()));
	TestFalse(TEXT("Session-wide budget rejects expanding more than 64 lanes"), Runner->StartDialogue(F.Script.Get(), Context.Get()));
	TestEqual(TEXT("Budget failure is terminal"), Runner->GetState(), ETerDialogueRunnerState::Failed);
	F.Script->Nodes = {Flow(TEXT("Entry"), ETerDialogueNodeType::Entry, TEXT("Fork")), Flow(TEXT("End"), ETerDialogueNodeType::End)};
	auto Fork = Flow(TEXT("Fork"), ETerDialogueNodeType::Fork); Fork.ParallelTargets = {TEXT("A"), TEXT("B")}; Fork.JoinNodeId = TEXT("Join");
	auto A = Flow(TEXT("A"), ETerDialogueNodeType::Delay, TEXT("Join")); A.DelaySeconds = 0.f;
	auto B = A; B.NodeId = TEXT("B");
	F.Script->Nodes.Append({Fork, A, B, Flow(TEXT("Join"), ETerDialogueNodeType::Join, TEXT("End"))});
	TestTrue(TEXT("Budget counters released for runner reuse"), Runner->StartDialogue(F.Script.Get(), Context.Get()));
	TestEqual(TEXT("Small replacement group completes"), Runner->GetState(), ETerDialogueRunnerState::Completed);
	F.Tick(11.f); TestEqual(TEXT("All old budget-group timers cancelled"), Runner->GetState(), ETerDialogueRunnerState::Completed);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerPlaybackLifecycleTest, "Ter.Dialogue.Playback.DeferredLifecycleAndCancel",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerPlaybackLifecycleTest::RunTest(const FString&)
{
	TerDialoguePlaybackTests::FFixture F;
	if (!TestNotNull(TEXT("Game world creates playback subsystem"), F.Manager)) { return false; }
	FTerDialoguePlayRequest Request = F.Request();
	TStrongObjectPtr<UTerDialoguePlaybackSession> Session(F.Manager->PlayDialogue(Request));
	TestEqual(TEXT("Playback is deferred"), Session->State, ETerDialoguePlaybackState::Preparing);
	TestNull(TEXT("Duplicate active request is rejected"), F.Manager->PlayDialogue(Request));
	F.Tick();
	TestEqual(TEXT("Action-only script completes without UI"), Session->State, ETerDialoguePlaybackState::Completed);
	TestNull(TEXT("Terminal session is not retained by manager"), F.Manager->FindSession(Session->RequestId));
	TestNull(TEXT("A retired request ID cannot be reused"), F.Manager->PlayDialogue(Request));
	TestEqual(TEXT("Retained runner keeps terminal state"), Session->Runner->GetState(), ETerDialogueRunnerState::Completed);
	TestNull(TEXT("No menu widget is created"), Session->Widget.Get());
	TStrongObjectPtr<UTerDialoguePlaybackSession> Cancelled(F.Manager->PlayDialogue(F.Request()));
	TestTrue(TEXT("Pending request can be stopped"), F.Manager->StopDialogue(Cancelled->RequestId));
	F.Tick();
	TestEqual(TEXT("Next-tick callback cannot restart cancelled playback"), Cancelled->State, ETerDialoguePlaybackState::Cancelled);
	TestNull(TEXT("Cancelled preparation never creates a runner"), Cancelled->Runner.Get());
	TestFalse(TEXT("Duplicate stop is ignored"), F.Manager->StopDialogue(Cancelled->RequestId));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerPlaybackMessagesTest, "Ter.Dialogue.Playback.MessagesAreWorldScoped",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerPlaybackMessagesTest::RunTest(const FString&)
{
	TerDialoguePlaybackTests::FFixture F;
	if (!TestNotNull(TEXT("Subsystem exists"), F.Manager)) { return false; }
	int32 Started = 0, Completed = 0, Cancelled = 0;
	auto& Messages = UGameplayMessageSubsystem::Get(F.Instance.Get());
	auto StartedHandle = Messages.RegisterListener<FTerDialoguePlaybackEvent>(TerDialogueTags::Play_Started,
		[&](FGameplayTag, const FTerDialoguePlaybackEvent& Event) { if (Event.World == F.Instance->GetWorld()) { ++Started; } });
	auto CompletedHandle = Messages.RegisterListener<FTerDialoguePlaybackEvent>(TerDialogueTags::Play_Completed,
		[&](FGameplayTag, const FTerDialoguePlaybackEvent&) { ++Completed; });
	auto CancelledHandle = Messages.RegisterListener<FTerDialoguePlaybackEvent>(TerDialogueTags::Play_Cancelled,
		[&](FGameplayTag, const FTerDialoguePlaybackEvent&) { ++Cancelled; });
	auto Request = F.Request();
	Messages.BroadcastMessage(TerDialogueTags::Play_Request, Request);
	TestNotNull(TEXT("Play message creates requested session"), F.Manager->FindSession(Request.RequestId));
	F.Tick();
	TestEqual(TEXT("One started event"), Started, 1); TestEqual(TEXT("One completed event"), Completed, 1);
	Request = F.Request(); Request.World = nullptr;
	Messages.BroadcastMessage(TerDialogueTags::Play_Request, Request);
	TestNull(TEXT("World-less message does not play in any world"), F.Manager->FindSession(Request.RequestId));
	Request.World = F.Instance->GetWorld();
	Messages.BroadcastMessage(TerDialogueTags::Play_Request, Request);
	FTerDialogueStopRequest Stop; Stop.World = nullptr; Stop.RequestId = Request.RequestId;
	Messages.BroadcastMessage(TerDialogueTags::Stop_Request, Stop);
	TestNotNull(TEXT("Stop without the matching world is ignored"), F.Manager->FindSession(Request.RequestId));
	Stop.World = F.Instance->GetWorld(); Messages.BroadcastMessage(TerDialogueTags::Stop_Request, Stop);
	F.Tick();
	TestEqual(TEXT("Exactly one cancelled event"), Cancelled, 1);
	TestEqual(TEXT("Cancelled session never starts"), Started, 1);
	StartedHandle.Unregister(); CompletedHandle.Unregister(); CancelledHandle.Unregister();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerPlaybackReadinessTest, "Ter.Dialogue.Playback.ReceiverReadinessAndOwnerCleanup",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerPlaybackReadinessTest::RunTest(const FString&)
{
	TerDialoguePlaybackTests::FFixture F;
	if (!TestNotNull(TEXT("Subsystem exists"), F.Manager)) { return false; }
	F.Policy->RequiredActions.AddTag(TerDialogueTags::Action_Request);
	auto Request = F.Request(); Request.Owner = F.Manager;
	TStrongObjectPtr<UTerDialoguePlaybackSession> Session(F.Manager->PlayDialogue(Request));
	F.Tick();
	TestEqual(TEXT("Missing receiver blocks start"), Session->State, ETerDialoguePlaybackState::Preparing);
	TestTrue(TEXT("Receiver declares exact-tag readiness"), F.Manager->RegisterReadyReceiver(F.Manager, nullptr, F.Policy->RequiredActions));
	F.Tick();
	TestEqual(TEXT("Ready receiver allows playback"), Session->State, ETerDialoguePlaybackState::Completed);
	TestTrue(TEXT("Second receiver can register"), F.Manager->RegisterReadyReceiver(F.Instance->GetWorld(), nullptr, F.Policy->RequiredActions));
	Session.Reset(F.Manager->PlayDialogue(F.Request())); F.Tick();
	TestEqual(TEXT("Multiple completion owners are rejected"), Session->State, ETerDialoguePlaybackState::Failed);
	F.Manager->UnregisterReceiver(F.Manager); F.Manager->UnregisterReceiver(F.Instance->GetWorld());
	Session.Reset(F.Manager->PlayDialogue(F.Request()));
	// A separate request with the same owner is cancelled too, even before asset loading starts.
	Request = F.Request(); Request.Owner = F.Manager;
	TStrongObjectPtr<UTerDialoguePlaybackSession> Owned(F.Manager->PlayDialogue(Request));
	F.Manager->StopDialoguesForOwner(F.Manager); F.Tick();
	TestEqual(TEXT("Owner cleanup cancels preparing sessions"), Owned->State, ETerDialoguePlaybackState::Cancelled);
	TestEqual(TEXT("Other owners are unaffected"), Session->State, ETerDialoguePlaybackState::Preparing);
	F.Manager->StopDialogue(Session->RequestId);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerPlaybackInvalidTest, "Ter.Dialogue.Playback.InvalidRequestsAndReentrantStop",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerPlaybackInvalidTest::RunTest(const FString&)
{
	TerDialoguePlaybackTests::FFixture F;
	if (!TestNotNull(TEXT("Subsystem exists"), F.Manager)) { return false; }
	auto Request = F.Request(); Request.Script.Reset();
	TStrongObjectPtr<UTerDialoguePlaybackSession> Session(F.Manager->PlayDialogue(Request)); F.Tick();
	TestEqual(TEXT("Missing script produces failed session"), Session->State, ETerDialoguePlaybackState::Failed);
	TestFalse(TEXT("Failure has a diagnostic"), Session->Error.IsEmpty());
	Request = F.Request();
	F.Policy->PreparationTimeoutSeconds = -1.f;
	Session.Reset(F.Manager->PlayDialogue(Request)); F.Tick();
	TestEqual(TEXT("Invalid timeout fails"), Session->State, ETerDialoguePlaybackState::Failed);
	F.Policy->PreparationTimeoutSeconds = 30.f;
	Request = F.Request();
	Session.Reset(F.Manager->PlayDialogue(Request));
	auto Handle = UGameplayMessageSubsystem::Get(F.Instance.Get()).RegisterListener<FTerDialoguePlaybackEvent>(TerDialogueTags::Play_Started,
		[&](FGameplayTag, const FTerDialoguePlaybackEvent& Event) { F.Manager->StopDialogue(Event.RequestId); });
	F.Tick();
	TestEqual(TEXT("Started callback can synchronously stop playback"), Session->State, ETerDialoguePlaybackState::Cancelled);
	TestEqual(TEXT("Runner cannot start after reentrant cancellation"), Session->Runner->GetState(), ETerDialogueRunnerState::Stopped);
	Handle.Unregister();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerPlaybackTimeoutTest, "Ter.Dialogue.Playback.PreparationTimeoutAndWorldEnd",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerPlaybackTimeoutTest::RunTest(const FString&)
{
	TerDialoguePlaybackTests::FFixture F;
	if (!TestNotNull(TEXT("Subsystem exists"), F.Manager)) { return false; }
	F.Policy->RequiredActions.AddTag(TerDialogueTags::Action_Request);
	F.Policy->PreparationTimeoutSeconds = .2f;
	TStrongObjectPtr<UTerDialoguePlaybackSession> Session(F.Manager->PlayDialogue(F.Request()));
	F.Tick(); F.Tick(); F.Tick(.15f);
	TestEqual(TEXT("Missing receiver cannot wait forever"), Session->State, ETerDialoguePlaybackState::Failed);
	TestFalse(TEXT("Preparation timeout explains readiness requirements"), Session->Error.IsEmpty());
	F.Policy->PreparationTimeoutSeconds = 30.f;
	Session.Reset(F.Manager->PlayDialogue(F.Request())); F.Tick();
	F.Manager->OnWorldEndPlay(*F.Instance->GetWorld());
	TestEqual(TEXT("World end cancels active preparation"), Session->State, ETerDialoguePlaybackState::Cancelled);
	TestNull(TEXT("World end rejects new requests"), F.Manager->PlayDialogue(F.Request()));
	auto Request = F.Request();
	UGameplayMessageSubsystem::Get(F.Instance.Get()).BroadcastMessage(TerDialogueTags::Play_Request, Request);
	TestNull(TEXT("World end removes the play message listener"), F.Manager->FindSession(Request.RequestId));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerReceiverPreloadTest, "Ter.Dialogue.Playback.ReceiverPreloadAndLateCallbacks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerReceiverPreloadTest::RunTest(const FString&)
{
	TerDialoguePlaybackTests::FFixture F;
	TStrongObjectPtr<UTerDialogueReceiverTestObject> Receiver(NewObject<UTerDialogueReceiverTestObject>(F.Instance->GetWorld()));
	F.Policy->RequiredActions.AddTag(TerDialogueTags::Action_Request);
	F.Policy->ReceiverLoadPolicy = ETerDialogueReceiverLoadPolicy::PreloadBeforePlay;
	F.Manager->RegisterReadyReceiver(Receiver.Get(), nullptr, F.Policy->RequiredActions);
	TStrongObjectPtr<UTerDialoguePlaybackSession> Session(F.Manager->PlayDialogue(F.Request()));
	F.Tick(); F.Tick();
	TestEqual(TEXT("Pending preparation called once"), Receiver->PrepareCount, 1);
	TestEqual(TEXT("Graph does not start before receiver is ready"), Session->State, ETerDialoguePlaybackState::Preparing);
	TestFalse(TEXT("Wrong receiver acknowledgement is rejected"), F.Manager->CompleteReceiverPreparation(Session->RequestId, F.Manager, true, FText()));
	TestTrue(TEXT("Pending receiver can finish preparation"), F.Manager->CompleteReceiverPreparation(Session->RequestId, Receiver.Get(), true, FText()));
	TestFalse(TEXT("Duplicate preparation completion rejected"), F.Manager->CompleteReceiverPreparation(Session->RequestId, Receiver.Get(), true, FText()));
	F.Tick();
	TestEqual(TEXT("Graph completes after ready"), Session->State, ETerDialoguePlaybackState::Completed);
	TestEqual(TEXT("Prepared receiver is released once"), Receiver->ReleaseCount, 1);
	TestFalse(TEXT("Normal completion is not cancellation"), Receiver->bLastReleaseCancelled);
	TestFalse(TEXT("Retired session callback rejected"), F.Manager->CompleteReceiverPreparation(Session->RequestId, Receiver.Get(), true, FText()));
	Session.Reset(F.Manager->PlayDialogue(F.Request())); F.Tick();
	F.Manager->UnregisterReceiver(Receiver.Get());
	TestEqual(TEXT("Receiver unregister fails pending session"), Session->State, ETerDialoguePlaybackState::Failed);
	TestTrue(TEXT("Failed preparation releases cancelled resources"), Receiver->bLastReleaseCancelled);
	TestFalse(TEXT("Old receiver callback cannot revive session"), F.Manager->CompleteReceiverPreparation(Session->RequestId, Receiver.Get(), true, FText()));
	// Completion may be inline; insertion must precede the interface invocation.
	Receiver->OnPrepare = [&](FGuid Id) { TestTrue(TEXT("Inline acknowledgement accepted"), F.Manager->CompleteReceiverPreparation(Id, Receiver.Get(), true, FText())); };
	F.Manager->RegisterReadyReceiver(Receiver.Get(), nullptr, F.Policy->RequiredActions);
	Session.Reset(F.Manager->PlayDialogue(F.Request())); F.Tick();
	TestEqual(TEXT("Inline acknowledgement starts graph safely"), Session->State, ETerDialoguePlaybackState::Completed);
	Receiver->OnPrepare = [&](FGuid Id) { F.Manager->StopDialogue(Id); };
	Session.Reset(F.Manager->PlayDialogue(F.Request())); F.Tick();
	TestEqual(TEXT("Receiver may cancel reentrantly during preload"), Session->State, ETerDialoguePlaybackState::Cancelled);
	TestNull(TEXT("Reentrant cancellation cannot start runner"), Session->Runner.Get());
	Receiver->OnPrepare = nullptr;
	F.Policy->PreparationTimeoutSeconds = .2f;
	Session.Reset(F.Manager->PlayDialogue(F.Request())); F.Tick(); F.Tick(.3f);
	TestEqual(TEXT("Pending preload is bounded by timeout"), Session->State, ETerDialoguePlaybackState::Failed);
	F.Manager->UnregisterReceiver(Receiver.Get());
	F.Manager->RegisterReadyReceiver(F.Manager, nullptr, F.Policy->RequiredActions);
	Session.Reset(F.Manager->PlayDialogue(F.Request())); F.Tick();
	TestEqual(TEXT("Preload does not silently accept receivers without interface"), Session->State, ETerDialoguePlaybackState::Failed);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerReceiverActionTest, "Ter.Dialogue.Playback.ReceiverOwnershipCancellationAndForget",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerReceiverActionTest::RunTest(const FString&)
{
	TerDialoguePlaybackTests::FFixture F;
	TGuardValue<TArray<FTerDialogueActionSchema>> SchemaGuard(GetMutableDefault<UTerDialogueSettings>()->ActionSchemas, {});
	FTerDialogueActionSchema Schema; Schema.ActionTag = TerDialogueTags::Action_Request;
	Schema.DefaultPayload.InitializeAs<FTerDialogueMovePayload>();
	GetMutableDefault<UTerDialogueSettings>()->ActionSchemas.Add(Schema);
	TStrongObjectPtr<UTerDialogueReceiverTestObject> Receiver(NewObject<UTerDialogueReceiverTestObject>(F.Instance->GetWorld()));
	FGameplayTagContainer Actions; Actions.AddTag(TerDialogueTags::Action_Request);
	F.Manager->RegisterReadyReceiver(Receiver.Get(), nullptr, Actions);
	FTerDialogueNodeData Action; Action.NodeId = TEXT("Action"); Action.Type = ETerDialogueNodeType::Action;
	Action.ActionTag = TerDialogueTags::Action_Request; Action.NextNodeId = TEXT("End");
	Action.ActionWaitPolicy = ETerDialogueActionWaitPolicy::WaitForCompletion; Action.ActionTimeoutSeconds = .2f;
	Action.ActionPayload = Schema.DefaultPayload; Action.ActionPayloadVersion = 1;
	Action.ActionPayload.GetMutable<FTerDialogueMovePayload>().Duration = 2.5f;
	F.Script->Nodes[0].NextNodeId = Action.NodeId; F.Script->Nodes.Insert(Action, 1);
	FTerDialogueActionRequest Last;
	bool bAcknowledgeForget = false, bForgetAccepted = false;
	auto Listener = UGameplayMessageSubsystem::Get(F.Instance.Get()).RegisterListener<FTerDialogueActionRequest>(Action.ActionTag,
		[&](FGameplayTag, const FTerDialogueActionRequest& Request)
		{
			Last = Request;
			if (bAcknowledgeForget && !Request.bWaitForCompletion)
			{ bForgetAccepted = F.Manager->CompleteReceiverAction(Request.SessionId, Request.RequestId, Receiver.Get(), true, FText()); }
		});
	TStrongObjectPtr<UTerDialoguePlaybackSession> Session(F.Manager->PlayDialogue(F.Request())); F.Tick();
	TestEqual(TEXT("Manager selects one completion owner"), Last.CompletionOwner.Get(), static_cast<UObject*>(Receiver.Get()));
	TestEqual(TEXT("Request identifies session"), Last.SessionId, Session->RequestId);
	if (TestTrue(TEXT("Request carries typed payload"), Last.Payload.IsValid()))
	{ TestEqual(TEXT("Typed request value retained"), Last.Payload.Get<FTerDialogueMovePayload>().Duration, 2.5f); }
	TestFalse(TEXT("Other receiver cannot complete action"), F.Manager->CompleteReceiverAction(Last.SessionId, Last.RequestId, F.Manager, true, FText()));
	TestTrue(TEXT("Owner can complete waiting action"), F.Manager->CompleteReceiverAction(Last.SessionId, Last.RequestId, Receiver.Get(), true, FText()));
	TestEqual(TEXT("Waiting action completion advances graph"), Session->State, ETerDialoguePlaybackState::Completed);
	TestEqual(TEXT("Successful action is not cancelled on release"), Receiver->CancelCount, 0);
	TestEqual(TEXT("Used receiver released even after action settled"), Receiver->ReleaseCount, 1);
	TestFalse(TEXT("Late completion rejected"), F.Manager->CompleteReceiverAction(Last.SessionId, Last.RequestId, Receiver.Get(), true, FText()));
	Session.Reset(F.Manager->PlayDialogue(F.Request())); F.Tick();
	const FGuid ReentrantId = Session->RequestId;
	Session->Runner->OnMessageActionSettled.AddLambda([&F, ReentrantId](FGuid) { F.Manager->StopDialogue(ReentrantId); });
	TestFalse(TEXT("Completion cannot resume after a reentrant stop"), F.Manager->CompleteReceiverAction(Last.SessionId, Last.RequestId, Receiver.Get(), true, FText()));
	TestEqual(TEXT("Reentrant settlement cancellation safely retires runner"), Session->State, ETerDialoguePlaybackState::Cancelled);
	// The external settlement callback runs before manager settlement. Completion was
	// rejected, so this request is still outstanding when the callback cancels it.
	TestEqual(TEXT("Reentrant stop cancels the unacknowledged request once"), Receiver->CancelCount, 1);
	Session.Reset(F.Manager->PlayDialogue(F.Request())); F.Tick(); F.Tick(.3f);
	TestEqual(TEXT("Waiting action timeout fails dialogue"), Session->State, ETerDialoguePlaybackState::Failed);
	TestEqual(TEXT("Timeout cancels outstanding receiver operation"), Receiver->CancelCount, 2);
	Session.Reset(F.Manager->PlayDialogue(F.Request())); F.Tick(); F.Manager->StopDialogue(Session->RequestId);
	TestEqual(TEXT("Explicit stop also cancels operation"), Receiver->CancelCount, 3);
	F.Script->Nodes[1].ActionWaitPolicy = ETerDialogueActionWaitPolicy::FireAndForget;
	Session.Reset(F.Manager->PlayDialogue(F.Request())); F.Tick();
	TestEqual(TEXT("Forget does not wait"), Session->State, ETerDialoguePlaybackState::Completed);
	TestEqual(TEXT("Normal graph completion preserves forget operation"), Receiver->CancelCount, 3);
	TestFalse(TEXT("Normal release is not cancellation"), Receiver->bLastReleaseCancelled);
	bAcknowledgeForget = true;
	Session.Reset(F.Manager->PlayDialogue(F.Request())); F.Tick();
	TestTrue(TEXT("Active forget request accepts owner acknowledgement"), bForgetAccepted);
	TestEqual(TEXT("Forget acknowledgement does not interrupt graph"), Session->State, ETerDialoguePlaybackState::Completed);
	TestEqual(TEXT("Acknowledged forget does not cancel receiver work"), Receiver->CancelCount, 3);
	F.Manager->UnregisterReceiver(Receiver.Get());
	Session.Reset(F.Manager->PlayDialogue(F.Request())); F.Tick();
	TestEqual(TEXT("Missing actual dispatch receiver fails immediately"), Session->State, ETerDialoguePlaybackState::Failed);
	Listener.Unregister(); return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerPlaybackDelayTest, "Ter.Dialogue.Playback.DelayCancelRestartAndZero",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerPlaybackDelayTest::RunTest(const FString&)
{
	TerDialoguePlaybackTests::FFixture F;
	if (!TestNotNull(TEXT("Subsystem exists"), F.Manager)) { return false; }
	FTerDialogueNodeData Delay; Delay.NodeId = TEXT("Delay"); Delay.Type = ETerDialogueNodeType::Delay;
	Delay.DelaySeconds = 1.f; Delay.NextNodeId = TEXT("End");
	F.Script->Nodes[0].NextNodeId = Delay.NodeId; F.Script->Nodes.Insert(Delay, 1);
	TStrongObjectPtr<UTerDialoguePlaybackSession> Session(F.Manager->PlayDialogue(F.Request())); F.Tick();
	TestEqual(TEXT("Positive delay waits"), Session->Runner->GetState(), ETerDialogueRunnerState::WaitingForDelay);
	TestFalse(TEXT("Input cannot skip delay"), Session->Runner->ContinueDialogue());
	FTerDialogueSnapshot Snapshot; FText Error;
	TestFalse(TEXT("Delay cannot be checkpointed"), Session->Runner->CaptureSnapshot(Snapshot, Error));
	F.Tick(.4f); TestEqual(TEXT("Before deadline remains running"), Session->State, ETerDialoguePlaybackState::Running);
	F.Tick(.7f); TestEqual(TEXT("Timer resumes to End"), Session->State, ETerDialoguePlaybackState::Completed);
	Session.Reset(F.Manager->PlayDialogue(F.Request())); F.Tick();
	F.Manager->StopDialogue(Session->RequestId); F.Tick(2.f);
	TestEqual(TEXT("Cancelled delay cannot complete later"), Session->State, ETerDialoguePlaybackState::Cancelled);
	TestEqual(TEXT("Cancelled runner stays stopped"), Session->Runner->GetState(), ETerDialogueRunnerState::Stopped);
	TStrongObjectPtr<UTerDialogueRunner> Runner(UTerDialogueRunner::CreateDialogueRunner(F.Instance.Get()));
	TStrongObjectPtr<UTerDialogueContext> Context(NewObject<UTerDialogueContext>(F.Instance.Get()));
	TestTrue(TEXT("Standalone delay starts"), Runner->StartDialogue(F.Script.Get(), Context.Get())); F.Tick(.4f);
	F.Script->Nodes[1].DelaySeconds = 2.f;
	TestTrue(TEXT("Restart replaces pending timer"), Runner->StartDialogue(F.Script.Get(), Context.Get()));
	F.Tick(.8f); TestEqual(TEXT("Old deadline cannot resume new run"), Runner->GetState(), ETerDialogueRunnerState::WaitingForDelay);
	F.Tick(1.3f); TestEqual(TEXT("New timer completes"), Runner->GetState(), ETerDialogueRunnerState::Completed);
	F.Script->Nodes[1].DelaySeconds = 0.f;
	Session.Reset(F.Manager->PlayDialogue(F.Request())); F.Tick();
	TestEqual(TEXT("Zero delay completes immediately"), Session->State, ETerDialoguePlaybackState::Completed);
	F.Script->Nodes[1].DelaySeconds = -1.f;
	TestFalse(TEXT("Negative native delay rejected"), F.Script->ValidateDialogue(Error));
	F.Script->Nodes[1].DelaySeconds = 1.f; F.Script->Nodes[1].NextNodeId = TEXT("Missing");
	TestFalse(TEXT("Missing Delay target rejected"), F.Script->ValidateDialogue(Error));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerPlaybackCinematicTest, "Ter.Dialogue.Playback.CinematicWithoutUIOrPlayer",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerPlaybackCinematicTest::RunTest(const FString&)
{
	TerDialoguePlaybackTests::FFixture F;
	if (!TestNotNull(TEXT("Subsystem exists"), F.Manager)) { return false; }
	F.Script->ExecutionMode = ETerDialogueExecutionMode::CinematicOnly;
	F.Policy->bShowUI = true;
	F.Policy->WidgetClass = FSoftObjectPath(TEXT("/Game/__MustNotLoadCinematicUI.Missing_C"));
	TStrongObjectPtr<UTerDialoguePlaybackSession> Session(F.Manager->PlayDialogue(F.Request())); F.Tick();
	TestEqual(TEXT("Cinematic bypasses UI class/player/root requirements"), Session->State, ETerDialoguePlaybackState::Completed);
	TestNull(TEXT("Cinematic never pushes a widget"), Session->Widget.Get());
	F.Script->ExecutionMode = ETerDialogueExecutionMode::Dialogue;
	Session.Reset(F.Manager->PlayDialogue(F.Request())); F.Tick();
	TestEqual(TEXT("Ordinary UI still validates missing player"), Session->State, ETerDialoguePlaybackState::Failed);
	FTerDialogueNodeData Line; Line.NodeId = TEXT("Line"); Line.Type = ETerDialogueNodeType::Line;
	Line.SpeakerId = TEXT("Speaker"); Line.TextId = TEXT("Text.Line"); Line.NextNodeId = TEXT("End");
	F.Script->Nodes[0].NextNodeId = Line.NodeId; F.Script->Nodes.Insert(Line, 1);
	F.Script->ExecutionMode = ETerDialogueExecutionMode::CinematicOnly; FText Error;
	TestFalse(TEXT("Hidden manual line rejected before running"), F.Script->ValidateDialogue(Error, false, false));
	F.Script->Nodes[1].AdvancePolicy = ETerDialogueAdvancePolicy::Timed; F.Script->Nodes[1].MinimumDisplaySeconds = 1.f;
	TestTrue(TEXT("Timed line is valid in cinematic"), F.Script->ValidateDialogue(Error, false, false));
	F.Script->Nodes[1].Type = ETerDialogueNodeType::Choice;
	TestFalse(TEXT("Hidden choices rejected"), F.Script->ValidateDialogue(Error, false, false));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerPlaybackCinematicSubDialogueTest, "Ter.Dialogue.Playback.CinematicSubDialogueDelayAndInputGuard",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerPlaybackCinematicSubDialogueTest::RunTest(const FString&)
{
	TerDialoguePlaybackTests::FFixture F;
	if (!TestNotNull(TEXT("Subsystem exists"), F.Manager)) { return false; }
	TStrongObjectPtr<UTerDialogueScriptDataAsset> Child(NewObject<UTerDialogueScriptDataAsset>());
	Child->DialogueId = TEXT("Child"); Child->EntryNodeId = TEXT("Entry");
	FTerDialogueNodeData Entry = F.Script->Nodes[0]; Entry.NextNodeId = TEXT("Pause");
	FTerDialogueNodeData Pause; Pause.NodeId = TEXT("Pause"); Pause.Type = ETerDialogueNodeType::Delay;
	Pause.DelaySeconds = .2f; Pause.NextNodeId = TEXT("Return");
	FTerDialogueNodeData Return; Return.NodeId = TEXT("Return"); Return.Type = ETerDialogueNodeType::Return;
	Child->Nodes = {Entry, Pause, Return};
	FTerDialogueNodeData Call; Call.NodeId = TEXT("Call"); Call.Type = ETerDialogueNodeType::SubDialogue;
	Call.NextNodeId = TEXT("Pause"); Call.SubDialogueAsset = FSoftObjectPath(Child.Get());
	F.Script->Nodes[0].NextNodeId = Call.NodeId;
	Pause.DelaySeconds = .5f; Pause.NextNodeId = TEXT("End");
	F.Script->Nodes.Insert(Call, 1); F.Script->Nodes.Insert(Pause, 2);
	F.Script->ExecutionMode = ETerDialogueExecutionMode::CinematicOnly;
	TStrongObjectPtr<UTerDialoguePlaybackSession> Session(F.Manager->PlayDialogue(F.Request())); F.Tick();
	TestEqual(TEXT("Child delay waits"), Session->Runner->GetState(), ETerDialogueRunnerState::WaitingForDelay);
	F.Tick(.3f);
	TestEqual(TEXT("Return resumes caller delay"), Session->Runner->GetState(), ETerDialogueRunnerState::WaitingForDelay);
	F.Tick(.2f); TestEqual(TEXT("Caller delay not skipped"), Session->State, ETerDialoguePlaybackState::Running);
	F.Tick(.4f); TestEqual(TEXT("Both delays complete"), Session->State, ETerDialoguePlaybackState::Completed);
	const FName TableId(TEXT("/Game/__TerDialogueAutomation/ST_Cinematic.ST_Cinematic"));
	TStrongObjectPtr<UStringTable> Table(NewObject<UStringTable>());
	Table->GetMutableStringTable()->SetSourceString(TEXT("Line"), TEXT("Hidden timed line"), FString());
	FStringTableRegistry::Get().RegisterStringTable(TableId, Table->GetMutableStringTable());
	auto* Speaker = NewObject<UTerDialogueSpeakerDataAsset>(Child.Get()); Speaker->SpeakerId = TEXT("Guide"); Child->SpeakerAssets.Add(Speaker);
	auto& Line = Child->Nodes[1]; Line.Type = ETerDialogueNodeType::Line; Line.TextId = TEXT("Line"); Line.SpeakerId = Speaker->SpeakerId;
	Line.ContentText = FNKMTextRef(TableId, TEXT("Line"));
	Session.Reset(F.Manager->PlayDialogue(F.Request())); F.Tick();
	TestEqual(TEXT("Ordinary child cannot introduce hidden manual input"), Session->State, ETerDialoguePlaybackState::Failed);
	Line.AdvancePolicy = ETerDialogueAdvancePolicy::Timed; Line.MinimumDisplaySeconds = .2f;
	Session.Reset(F.Manager->PlayDialogue(F.Request())); F.Tick();
	TestEqual(TEXT("Hidden timed child Line executes"), Session->Runner->GetState(), ETerDialogueRunnerState::WaitingForContinue);
	TestNull(TEXT("Timed child does not create UI"), Session->Widget.Get());
	TestFalse(TEXT("Hidden timed line cannot be skipped manually"), Session->Runner->ContinueDialogue());
	F.Tick(.3f); F.Tick(.6f);
	TestEqual(TEXT("Hidden timed child returns and completes"), Session->State, ETerDialoguePlaybackState::Completed);
	FStringTableRegistry::Get().UnregisterStringTable(TableId);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerPlaybackVisibilityScopesTest, "Ter.Dialogue.Playback.VisibilityCallScopesAndReentrancy",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerPlaybackVisibilityScopesTest::RunTest(const FString&)
{
	TerDialoguePlaybackTests::FFixture F;
	TStrongObjectPtr<UTerDialogueScriptDataAsset> Child(NewObject<UTerDialogueScriptDataAsset>());
	Child->DialogueId = TEXT("Child"); Child->EntryNodeId = TEXT("Entry");
	auto Entry = F.Script->Nodes[0]; Entry.NextNodeId = TEXT("Hide");
	FTerDialogueNodeData Hide; Hide.NodeId = TEXT("Hide"); Hide.Type = ETerDialogueNodeType::SetUIVisibility;
	Hide.bUIVisible = false; Hide.NextNodeId = TEXT("Pause");
	FTerDialogueNodeData Pause; Pause.NodeId = TEXT("Pause"); Pause.Type = ETerDialogueNodeType::Delay;
	Pause.DelaySeconds = .2f; Pause.NextNodeId = TEXT("Return");
	FTerDialogueNodeData Return; Return.NodeId = TEXT("Return"); Return.Type = ETerDialogueNodeType::Return;
	Child->Nodes = {Entry, Hide, Pause, Return};
	FTerDialogueNodeData Call; Call.NodeId = TEXT("Call"); Call.Type = ETerDialogueNodeType::SubDialogue;
	Call.SubDialogueAsset = FSoftObjectPath(Child.Get()); Call.NextNodeId = TEXT("Pause");
	F.Script->Nodes[0].NextNodeId = Call.NodeId; Pause.DelaySeconds = 1.f; Pause.NextNodeId = TEXT("End");
	F.Script->Nodes.Insert(Call, 1); F.Script->Nodes.Insert(Pause, 2);
	TStrongObjectPtr<UTerDialoguePlaybackSession> Session(F.Manager->PlayDialogue(F.Request())); F.Tick();
	TestFalse(TEXT("Child hides inherited visible UI"), Session->Runner->IsUIVisible());
	F.Tick(.3f); TestTrue(TEXT("Return restores caller visibility"), Session->Runner->IsUIVisible());
	TestEqual(TEXT("Caller resumes its own Delay"), Session->Runner->GetState(), ETerDialogueRunnerState::WaitingForDelay);
	F.Manager->StopDialogue(Session->RequestId);
	TStrongObjectPtr<UTerDialogueRunner> Runner(UTerDialogueRunner::CreateDialogueRunner(F.Instance.Get()));
	TStrongObjectPtr<UTerDialogueContext> Context(NewObject<UTerDialogueContext>(F.Instance.Get()));
	Runner->ApplyUIVisibility.BindLambda([&](bool bVisible, FText&) { if (!bVisible) { Runner->StopDialogue(); } return true; });
	TestFalse(TEXT("Reentrant stop during hide aborts old flow safely"), Runner->StartDialogue(F.Script.Get(), Context.Get()));
	TestEqual(TEXT("Hide callback cannot revive stopped runner"), Runner->GetState(), ETerDialogueRunnerState::Stopped);
	Runner->ApplyUIVisibility.Unbind();
	Runner->ApplyUIVisibility.BindLambda([](bool bVisible, FText& Error) { if (!bVisible) { Error = FText::FromString(TEXT("UI adapter unavailable")); return false; } return true; });
	TestFalse(TEXT("UI adapter failure fails dialogue rather than hanging"), Runner->StartDialogue(F.Script.Get(), Context.Get()));
	TestEqual(TEXT("UI failure is terminal"), Runner->GetState(), ETerDialogueRunnerState::Failed);
	Runner->ApplyUIVisibility.Unbind();
	TStrongObjectPtr<UTerDialogueScriptDataAsset> Replacement(NewObject<UTerDialogueScriptDataAsset>());
	Replacement->DialogueId = TEXT("Replacement"); Replacement->EntryNodeId = TEXT("Entry");
	Entry.NextNodeId = TEXT("End"); Replacement->Nodes = {Entry, F.Script->Nodes.Last()};
	bool bReplaced = false;
	Runner->ApplyUIVisibility.BindLambda([&](bool bVisible, FText&)
	{
		if (!bVisible && !bReplaced) { bReplaced = true; Runner->StartDialogue(Replacement.Get(), Context.Get()); }
		return true;
	});
	Runner->StartDialogue(F.Script.Get(), Context.Get());
	TestTrue(TEXT("Visibility callback replaces session"), bReplaced);
	TestEqual(TEXT("Replacement does not remain idle behind old loop"), Runner->GetState(), ETerDialogueRunnerState::Completed);
	Runner->ApplyUIVisibility.Unbind();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerActionResultBranchTest, "Ter.Dialogue.Results.TypedQTEBranchAndCorrelation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerActionResultBranchTest::RunTest(const FString&)
{
	using namespace TerDialoguePlaybackTests; FFixture F;
	TGuardValue<TArray<FTerDialogueActionSchema>> Schemas(GetMutableDefault<UTerDialogueSettings>()->ActionSchemas, {});
	FTerDialogueActionSchema Schema; Schema.ActionTag = TerDialogueTags::Action_Request;
	Schema.DefaultResultPayload.InitializeAs<FTerDialogueUITestQTEResult>();
	Schema.AllowedOutcomes.AddTag(TerDialogueTags::Emotion_Happy); Schema.AllowedOutcomes.AddTag(TerDialogueTags::Emotion_Angry);
	GetMutableDefault<UTerDialogueSettings>()->ActionSchemas.Add(Schema);
	TStrongObjectPtr<UTerDialogueReceiverTestObject> Receiver(NewObject<UTerDialogueReceiverTestObject>(F.Instance->GetWorld()));
	F.Manager->RegisterReadyReceiver(Receiver.Get(), nullptr, FGameplayTagContainer(Schema.ActionTag));
	FTerDialogueActionRequest Request;
	auto Listener = UGameplayMessageSubsystem::Get(F.Instance.Get()).RegisterListener<FTerDialogueActionRequest>(Schema.ActionTag,
		[&](FGameplayTag, const FTerDialogueActionRequest& R) { Request = R; });
	auto Action = Flow(TEXT("Action"), ETerDialogueNodeType::Action, TEXT("Branch"));
	Action.ActionTag = Schema.ActionTag; Action.ActionWaitPolicy = ETerDialogueActionWaitPolicy::WaitForCompletion; Action.ResultKey = TEXT("QTE");
	auto Branch = Flow(TEXT("Branch"), ETerDialogueNodeType::Branch); Branch.DefaultNodeId = TEXT("Failure");
	FTerDialogueBranchCase Case; Case.CaseId = TEXT("Score"); Case.TargetNodeId = TEXT("Success");
	Case.Condition.Source = ETerDialogueConditionSource::ActionResult; Case.Condition.Result.ResultKey = TEXT("QTE");
	Case.Condition.Result.Field = TEXT("Score"); Case.Condition.Result.Comparison = ETerDialogueResultComparison::GreaterOrEqual; Case.Condition.Result.Value = TEXT("80");
	Branch.BranchCases.Add(Case);
	auto Success = Flow(TEXT("Success"), ETerDialogueNodeType::Delay, TEXT("End")); Success.DelaySeconds = .1f;
	auto Failure = Flow(TEXT("Failure"), ETerDialogueNodeType::Delay, TEXT("End")); Failure.DelaySeconds = 5.f;
	F.Script->Nodes = {Flow(TEXT("Entry"), ETerDialogueNodeType::Entry, TEXT("Action")), Action, Branch, Success, Failure, Flow(TEXT("End"), ETerDialogueNodeType::End)};
	TStrongObjectPtr<UTerDialoguePlaybackSession> Session(F.Manager->PlayDialogue(F.Request())); F.Tick(.01f);
	if (!TestNotNull(TEXT("Runner prepared"), Session->Runner.Get())) { Listener.Unregister(); return false; }
	FTerDialogueActionCompletion Completion; Completion.SessionId = Request.SessionId; Completion.RequestId = Request.RequestId;
	Completion.OutcomeTag = TerDialogueTags::Emotion_Happy; Completion.PayloadVersion = 1; Completion.Payload = Schema.DefaultResultPayload;
	Completion.Payload.GetMutable<FTerDialogueUITestQTEResult>().Score = 100;
	TestFalse(TEXT("Wrong owner rejected"), F.Manager->CompleteReceiverActionWithResult(F.Instance.Get(), Completion));
	FTerDialogueStoredActionResult Contract; Contract.ActionTag = Schema.ActionTag; Contract.PayloadVersion = 1;
	Contract.Payload = Completion.Payload; Contract.OutcomeTag = Completion.OutcomeTag; FText ContractError;
	TestTrue(TEXT("Registered typed result validates"), TerDialogueActionResults::Validate(Schema.ActionTag, Contract, ContractError));
	Contract.PayloadVersion = 2;
	TestFalse(TEXT("Wrong result version rejected"), TerDialogueActionResults::Validate(Schema.ActionTag, Contract, ContractError)); Contract.PayloadVersion = 1;
	Contract.Payload.GetMutable<FTerDialogueUITestQTEResult>().ElapsedSeconds = std::numeric_limits<float>::quiet_NaN();
	TestFalse(TEXT("Non-finite result field rejected"), TerDialogueActionResults::Validate(Schema.ActionTag, Contract, ContractError));
	auto Predicate = Case.Condition.Result; Predicate.Field = TEXT("MissingField");
	TestFalse(TEXT("Unknown result branch field rejected"), TerDialogueActionResults::ValidatePredicate(Schema.ActionTag, Predicate, ContractError));
	Predicate.Field = TEXT("Status"); Predicate.Value = TEXT("Completed");
	TestFalse(TEXT("Non-equality status comparison rejected"), TerDialogueActionResults::ValidatePredicate(Schema.ActionTag, Predicate, ContractError));
	TestTrue(TEXT("QTE completion accepted"), F.Manager->CompleteReceiverActionWithResult(Receiver.Get(), Completion));
	FTerDialogueStoredActionResult Stored;
	TestTrue(TEXT("Typed result retained in call frame"), Session->Runner->GetActionResult(TEXT("QTE"), Stored));
	TestEqual(TEXT("Stored score"), Stored.Payload.Get<FTerDialogueUITestQTEResult>().Score, 100);
	TestFalse(TEXT("Duplicate result rejected"), F.Manager->CompleteReceiverActionWithResult(Receiver.Get(), Completion));
	F.Tick(.2f); TestEqual(TEXT("Score selects short successful branch"), Session->State, ETerDialoguePlaybackState::Completed);
	Session.Reset(F.Manager->PlayDialogue(F.Request())); F.Tick(.01f);
	Completion.SessionId = Request.SessionId; Completion.RequestId = Request.RequestId;
	Completion.OutcomeTag = TerDialogueTags::Emotion_Angry; Completion.Payload.GetMutable<FTerDialogueUITestQTEResult>().Score = 0;
	TestTrue(TEXT("Player failure is a completed QTE"), F.Manager->CompleteReceiverActionWithResult(Receiver.Get(), Completion));
	F.Tick(.2f); TestEqual(TEXT("Failure takes fallback without failing session"), Session->State, ETerDialoguePlaybackState::Running);
	F.Manager->StopDialogue(Session->RequestId);
	TestFalse(TEXT("Late response after cancellation rejected"), F.Manager->CompleteReceiverActionWithResult(Receiver.Get(), Completion));
	F.Script->Nodes[1].ExecutionFailureTarget = TEXT("Failure");
	Session.Reset(F.Manager->PlayDialogue(F.Request())); F.Tick(.01f);
	Completion = FTerDialogueActionCompletion(); Completion.SessionId = Request.SessionId; Completion.RequestId = Request.RequestId;
	Completion.Status = ETerDialogueActionStatus::Failed; Completion.Error = FText::FromString(TEXT("Expected receiver load failure"));
	TestTrue(TEXT("Technical failure enters explicit recovery"), F.Manager->CompleteReceiverActionWithResult(Receiver.Get(), Completion));
	TestEqual(TEXT("Recovery keeps session alive"), Session->State, ETerDialoguePlaybackState::Running);
	TestTrue(TEXT("Recovery can inspect failure status"), Session->Runner->GetActionResult(TEXT("QTE"), Stored));
	TestEqual(TEXT("Technical status is separate from QTE outcome"), Stored.Status, ETerDialogueActionStatus::Failed);
	F.Manager->StopDialogue(Session->RequestId);
	Listener.Unregister(); return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerActionSkipTest, "Ter.Dialogue.Results.SkipAcknowledgementFrozenRequestsAndTimeout",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerActionSkipTest::RunTest(const FString&)
{
	using namespace TerDialoguePlaybackTests; FFixture F;
	TGuardValue<TArray<FTerDialogueActionSchema>> Schemas(GetMutableDefault<UTerDialogueSettings>()->ActionSchemas, {});
	FTerDialogueActionSchema Schema; Schema.ActionTag = TerDialogueTags::Action_Request; Schema.bAllowSkip = true;
	GetMutableDefault<UTerDialogueSettings>()->ActionSchemas.Add(Schema);
	TStrongObjectPtr<UTerDialogueReceiverTestObject> Receiver(NewObject<UTerDialogueReceiverTestObject>(F.Instance->GetWorld())); Receiver->bSupportsSkip = true;
	F.Manager->RegisterReadyReceiver(Receiver.Get(), nullptr, FGameplayTagContainer(Schema.ActionTag));
	auto Action = Flow(TEXT("A"), ETerDialogueNodeType::Action, TEXT("B")); Action.ActionTag = Schema.ActionTag;
	Action.ActionWaitPolicy = ETerDialogueActionWaitPolicy::WaitForCompletion;
	auto Second = Action; Second.NodeId = TEXT("B"); Second.NextNodeId = TEXT("End");
	F.Script->Nodes = {Flow(TEXT("Entry"), ETerDialogueNodeType::Entry, TEXT("A")), Action, Second, Flow(TEXT("End"), ETerDialogueNodeType::End)};
	FTerDialogueActionRequest Current;
	auto ActionListener = UGameplayMessageSubsystem::Get(F.Instance.Get()).RegisterListener<FTerDialogueActionRequest>(Schema.ActionTag,
		[&](FGameplayTag, const FTerDialogueActionRequest& R) { Current = R; });
	int32 SkipCount = 0; bool bAcknowledge = true;
	auto SkipListener = UGameplayMessageSubsystem::Get(F.Instance.Get()).RegisterListener<FTerDialogueActionSkipRequest>(TerDialogueTags::Action_Skip_Request,
		[&](FGameplayTag, const FTerDialogueActionSkipRequest& R)
		{
			++SkipCount;
			if (!bAcknowledge) { return; }
			FTerDialogueActionCompletion C; C.SessionId = R.SessionId; C.RequestId = R.RequestId; C.SkipRequestId = R.SkipRequestId; C.Status = ETerDialogueActionStatus::Skipped;
			TestTrue(TEXT("Receiver acknowledges skip after cleanup"), F.Manager->CompleteReceiverActionWithResult(Receiver.Get(), C));
		});
	TStrongObjectPtr<UTerDialoguePlaybackSession> Session(F.Manager->PlayDialogue(F.Request())); F.Tick(.01f);
	Receiver->bSupportsSkip = false;
	TestFalse(TEXT("Unsupported receiver is not forced forward"), Session->RequestSkip());
	Receiver->bSupportsSkip = true;
	GetMutableDefault<UTerDialogueSettings>()->ActionSchemas[0].bConsumesAdvanceInput = true;
	TestFalse(TEXT("QTE-owned advance input cannot implicitly skip"), Session->RequestSkip(false));
	TestTrue(TEXT("First skip accepted"), Session->RequestSkip());
	TestEqual(TEXT("New Action is not included in same click"), SkipCount, 1);
	TestEqual(TEXT("Runner now waits on B"), Current.NodeId, FName(TEXT("B")));
	TestTrue(TEXT("Second deliberate click completes B"), Session->RequestSkip());
	TestEqual(TEXT("Skip resumes normal flow"), Session->State, ETerDialoguePlaybackState::Completed);
	bAcknowledge = false; SkipCount = 0;
	F.Policy->SkipAcknowledgementTimeoutSeconds = .001f;
	Session.Reset(F.Manager->PlayDialogue(F.Request())); F.Tick(.01f);
	TestTrue(TEXT("Pending skip accepted"), Session->RequestSkip());
	TestTrue(TEXT("Duplicate click reports pending"), Session->RequestSkip());
	TestEqual(TEXT("Duplicate request not dispatched"), SkipCount, 1);
	FPlatformProcess::Sleep(.01f); F.Manager->Tick(0.f);
	TestEqual(TEXT("Skip acknowledgement watchdog fails session"), Session->State, ETerDialoguePlaybackState::Failed);
	TestTrue(TEXT("Unresponsive operation cancelled"), Receiver->CancelCount > 0);
	bAcknowledge = true;
	auto Fire = Action; Fire.ActionWaitPolicy = ETerDialogueActionWaitPolicy::FireAndForget; Fire.NextNodeId = TEXT("Pause");
	auto Pause = Flow(TEXT("Pause"), ETerDialogueNodeType::Delay, TEXT("End")); Pause.DelaySeconds = 1.f;
	F.Script->Nodes = {Flow(TEXT("Entry"), ETerDialogueNodeType::Entry, TEXT("A")), Fire, Pause, Flow(TEXT("End"), ETerDialogueNodeType::End)};
	Session.Reset(F.Manager->PlayDialogue(F.Request())); F.Tick(.01f);
	TestFalse(TEXT("FireAndForget excluded without explicit participation"), Session->RequestSkip());
	F.Manager->StopDialogue(Session->RequestId); F.Script->Nodes[1].bSkipFireAndForget = true;
	Session.Reset(F.Manager->PlayDialogue(F.Request())); F.Tick(.01f);
	TestTrue(TEXT("Explicit FireAndForget skip accepted"), Session->RequestSkip());
	TestEqual(TEXT("FireAndForget acknowledgement does not advance flow"), Session->Runner->GetState(), ETerDialogueRunnerState::WaitingForDelay);
	F.Manager->StopDialogue(Session->RequestId);
	ActionListener.Unregister(); SkipListener.Unregister(); return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerActionResultScopesTest, "Ter.Dialogue.Results.JoinMergeSubDialogueAndRepeatedSlots",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTerActionResultScopesTest::RunTest(const FString&)
{
	using namespace TerDialoguePlaybackTests; FFixture F;
	TGuardValue<TArray<FTerDialogueActionSchema>> Schemas(GetMutableDefault<UTerDialogueSettings>()->ActionSchemas, {});
	FTerDialogueActionSchema Schema; Schema.ActionTag = TerDialogueTags::Action_Request;
	GetMutableDefault<UTerDialogueSettings>()->ActionSchemas.Add(Schema);
	TStrongObjectPtr<UTerDialogueReceiverTestObject> Receiver(NewObject<UTerDialogueReceiverTestObject>(F.Instance.Get()));
	F.Manager->RegisterReadyReceiver(Receiver.Get(), nullptr, FGameplayTagContainer(Schema.ActionTag));
	auto Fork = Flow(TEXT("Fork"), ETerDialogueNodeType::Parallel); Fork.ParallelTargets = {TEXT("A"), TEXT("B")}; Fork.JoinNodeId = TEXT("Join");
	auto A = Flow(TEXT("A"), ETerDialogueNodeType::Action, TEXT("Join")); A.ActionTag = Schema.ActionTag;
	A.ActionWaitPolicy = ETerDialogueActionWaitPolicy::WaitForCompletion; A.ResultKey = TEXT("Value");
	auto B = A; B.NodeId = TEXT("B");
	auto Pause = Flow(TEXT("Pause"), ETerDialogueNodeType::Delay, TEXT("End")); Pause.DelaySeconds = 1.f;
	F.Script->Nodes = {Flow(TEXT("Entry"), ETerDialogueNodeType::Entry, TEXT("Fork")), Fork, A, B,
		Flow(TEXT("Join"), ETerDialogueNodeType::Join, TEXT("Pause")), Pause, Flow(TEXT("End"), ETerDialogueNodeType::End)};
	TArray<FTerDialogueActionRequest> Requests;
	auto Listener = UGameplayMessageSubsystem::Get(F.Instance.Get()).RegisterListener<FTerDialogueActionRequest>(Schema.ActionTag,
		[&](FGameplayTag, const FTerDialogueActionRequest& R) { Requests.Add(R); });
	auto Complete = [&](const FTerDialogueActionRequest& R)
	{ return F.Manager->CompleteReceiverAction(R.SessionId, R.RequestId, Receiver.Get(), true, FText()); };
	TStrongObjectPtr<UTerDialoguePlaybackSession> Session(F.Manager->PlayDialogue(F.Request())); F.Tick(.01f);
	if (!TestEqual(TEXT("Two requests dispatched"), Requests.Num(), 2)) { Listener.Unregister(); return false; }
	Complete(Requests[1]); Complete(Requests[0]);
	FTerDialogueStoredActionResult Result;
	TestTrue(TEXT("Join retains stable A slot independent of completion order"), Session->Runner->GetActionResult(TEXT("A.Value"), Result));
	TestTrue(TEXT("Join retains stable B slot"), Session->Runner->GetActionResult(TEXT("B.Value"), Result));
	TestFalse(TEXT("Lane-local slot does not leak as unqualified result"), Session->Runner->GetActionResult(TEXT("Value"), Result));
	F.Manager->StopDialogue(Session->RequestId);
	F.Script->Nodes[4].Type = ETerDialogueNodeType::Merge; Requests.Reset();
	Session.Reset(F.Manager->PlayDialogue(F.Request())); F.Tick(.01f);
	Complete(Requests[1]);
	TestTrue(TEXT("Merge retains winning B result"), Session->Runner->GetActionResult(TEXT("B.Value"), Result));
	TestFalse(TEXT("Merge excludes losing A result"), Session->Runner->GetActionResult(TEXT("A.Value"), Result));
	TestFalse(TEXT("Late loser cannot change merged state"), Complete(Requests[0]));
	F.Manager->StopDialogue(Session->RequestId);
	TStrongObjectPtr<UTerDialogueScriptDataAsset> Child(NewObject<UTerDialogueScriptDataAsset>());
	Child->DialogueId = TEXT("ChildResults"); Child->EntryNodeId = TEXT("Entry"); A.NextNodeId = TEXT("Return");
	Child->Nodes = {Flow(TEXT("Entry"), ETerDialogueNodeType::Entry, TEXT("A")), A, Flow(TEXT("Return"), ETerDialogueNodeType::Return)};
	auto Call = Flow(TEXT("Call"), ETerDialogueNodeType::SubDialogue, TEXT("Pause")); Call.SubDialogueAsset = FSoftObjectPath(Child.Get());
	Call.SubDialogueResultExports.Add(TEXT("Value"), TEXT("ChildResult"));
	F.Script->Nodes = {Flow(TEXT("Entry"), ETerDialogueNodeType::Entry, TEXT("Call")), Call, Pause, Flow(TEXT("End"), ETerDialogueNodeType::End)};
	Requests.Reset(); Session.Reset(F.Manager->PlayDialogue(F.Request())); F.Tick(.01f); Complete(Requests.Last());
	TestTrue(TEXT("Child exports explicit output to parent"), Session->Runner->GetActionResult(TEXT("ChildResult"), Result));
	TestFalse(TEXT("Child's local slot remains isolated"), Session->Runner->GetActionResult(TEXT("Value"), Result));
	F.Manager->StopDialogue(Session->RequestId);
	A.NextNodeId = TEXT("B"); B.NextNodeId = TEXT("End");
	F.Script->Nodes = {Flow(TEXT("Entry"), ETerDialogueNodeType::Entry, TEXT("A")), A, B, Flow(TEXT("End"), ETerDialogueNodeType::End)};
	Requests.Reset(); Session.Reset(F.Manager->PlayDialogue(F.Request())); F.Tick(.01f); Complete(Requests[0]);
	TestEqual(TEXT("Second Action reuses result slot"), Requests.Last().NodeId, FName(TEXT("B")));
	TestFalse(TEXT("Repeated result is cleared before second dispatch"), Session->Runner->GetActionResult(TEXT("Value"), Result));
	F.Manager->StopDialogue(Session->RequestId);
	// Results from a group nested inside an outer lane keep both stable prefixes.
	Fork.ParallelTargets = {TEXT("Nested"), TEXT("Other")}; Fork.JoinNodeId = TEXT("Join");
	auto Nested = Fork; Nested.NodeId = TEXT("Nested"); Nested.ParallelTargets = {TEXT("A"), TEXT("B")}; Nested.JoinNodeId = TEXT("InnerJoin");
	A.NextNodeId = B.NextNodeId = TEXT("InnerJoin");
	auto Other = Flow(TEXT("Other"), ETerDialogueNodeType::Delay, TEXT("Join")); Other.DelaySeconds = .1f;
	auto Branch = Flow(TEXT("Branch"), ETerDialogueNodeType::Branch); Branch.DefaultNodeId = TEXT("Failure");
	FTerDialogueBranchCase Case; Case.CaseId = TEXT("NestedResult"); Case.TargetNodeId = TEXT("Pause");
	Case.Condition.Source = ETerDialogueConditionSource::ActionResult; Case.Condition.Result.ResultKey = TEXT("Nested.A.Value");
	Case.Condition.Result.Field = TEXT("Status"); Case.Condition.Result.Value = TEXT("Completed"); Branch.BranchCases.Add(Case);
	auto Failure = Pause; Failure.NodeId = TEXT("Failure"); Failure.DelaySeconds = 5.f;
	F.Script->Nodes = {Flow(TEXT("Entry"), ETerDialogueNodeType::Entry, TEXT("Fork")), Fork, Nested, A, B, Other,
		Flow(TEXT("InnerJoin"), ETerDialogueNodeType::Join, TEXT("Join")), Flow(TEXT("Join"), ETerDialogueNodeType::Join, TEXT("Branch")), Branch, Pause, Failure, Flow(TEXT("End"), ETerDialogueNodeType::End)};
	Requests.Reset(); Session.Reset(F.Manager->PlayDialogue(F.Request())); F.Tick(.01f);
	if (TestEqual(TEXT("Nested result Branch validates and dispatches lanes"), Requests.Num(), 2))
	{
		Complete(Requests[0]); Complete(Requests[1]); F.Tick(.2f);
		TestTrue(TEXT("Nested Join publishes both lane prefixes"), Session->Runner->GetActionResult(TEXT("Nested.A.Value"), Result));
		F.Tick(1.1f); TestEqual(TEXT("Nested result selects success branch"), Session->State, ETerDialoguePlaybackState::Completed);
	}
	F.Manager->StopDialogue(Session->RequestId); Listener.Unregister(); return true;
}

#endif
