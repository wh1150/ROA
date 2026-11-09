#include "Dialogue/TerDialogueRunner.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Dialogue/TerDialogueGameplayTags.h"
#include "Dialogue/TerDialogueScriptDataAsset.h"
#include "Dialogue/TerDialogueSpeakerDataAsset.h"
#include "Engine/AssetManager.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
#include "NKMLocalizationSubsystem.h"
#include "UObject/StrongObjectPtr.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerDialogueRunner)

#define LOCTEXT_NAMESPACE "TerDialogueRunner"

UTerDialogueRunner* UTerDialogueRunner::CreateDialogueRunner(UObject* WorldContextObject)
{
	if (!IsValid(WorldContextObject))
	{
		return nullptr;
	}
	UObject* Outer = WorldContextObject;
	if (GEngine)
	{
		if (UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull))
		{
			Outer = World->GetGameInstance() ? static_cast<UObject*>(World->GetGameInstance()) : World;
		}
	}
	return NewObject<UTerDialogueRunner>(Outer);
}

UWorld* UTerDialogueRunner::GetWorld() const
{
	return HasAnyFlags(RF_ClassDefaultObject) || !GetOuter() ? nullptr : GetOuter()->GetWorld();
}

bool UTerDialogueRunner::StartDialogue(
	UTerDialogueScriptDataAsset* Script,
	UTerDialogueContext* Context)
{
	const uint64 ExpectedSession = SessionGeneration + 1;
	StopDialogue();
	if (SessionGeneration != ExpectedSession) { return false; }
	if (!IsValid(Script) || !IsValid(Context))
	{
		return FailDialogue(LOCTEXT("InvalidStart", "Dialogue requires a valid script and context."));
	}

	FText ValidationError;
	if (!Script->ValidateDialogue(ValidationError))
	{
		return FailDialogue(ValidationError);
	}
	if (UWorld* World = GetWorld())
	{
		if (UGameInstance* GameInstance = World->GetGameInstance())
		{
			if (UNKMLocalizationSubsystem* Localization = GameInstance->GetSubsystem<UNKMLocalizationSubsystem>();
				Localization && !Localization->AreStringTablesReady())
			{
				return FailDialogue(LOCTEXT("LocalizationNotReady", "Localization String Tables are not ready."));
			}
		}
	}

	RuntimeContext = Context;
	FTerDialogueRuntimeFrame& RootFrame = Frames.AddDefaulted_GetRef();
	RootFrame.Script = Script;
	RootFrame.CurrentNodeId = Script->EntryNodeId;
	RootFrame.bUIVisible = Script->ExecutionMode != ETerDialogueExecutionMode::CinematicOnly;
	State = ETerDialogueRunnerState::Idle;
	if (!PublishUIVisibility()) { return false; }
	return AdvanceUntilPresentation();
}

bool UTerDialogueRunner::ContinueDialogue()
{
	if (!CanContinue() || Frames.IsEmpty())
	{
		return false;
	}
	Frames.Last().CurrentNodeId = PendingNextNodeId;
	PendingNextNodeId = NAME_None;
	State = ETerDialogueRunnerState::Idle;
	const uint64 ExpectedSession = SessionGeneration;
	InvalidatePresentation();
	return ExpectedSession == SessionGeneration && AdvanceUntilPresentation();
}

bool UTerDialogueRunner::SelectChoice(const FName ChoiceId)
{
	if (State != ETerDialogueRunnerState::WaitingForChoice || Frames.IsEmpty())
	{
		return false;
	}
	const FTerDialogueNodeData* Node = FindCurrentNode();
	if (!Node || Node->Type != ETerDialogueNodeType::Choice)
	{
		return FailDialogue(LOCTEXT("ChoiceStateInvalid", "The active Dialogue choice is no longer valid."));
	}
	const FTerDialogueChoice* Choice = Node->Choices.FindByPredicate(
		[ChoiceId](const FTerDialogueChoice& Candidate) { return Candidate.ChoiceId == ChoiceId; });
	if (!Choice)
	{
		return false;
	}
	Frames.Last().CurrentNodeId = Choice->TargetNodeId;
	State = ETerDialogueRunnerState::Idle;
	const uint64 ExpectedSession = SessionGeneration;
	InvalidatePresentation();
	return ExpectedSession == SessionGeneration && AdvanceUntilPresentation();
}

bool UTerDialogueRunner::CompletePendingAction(const bool bSucceeded, const FText Error)
{
	return bDispatchingLegacyAction && !bPendingMessageAction
		&& CompleteAction(PendingActionRequestId, bSucceeded, Error);
}

bool UTerDialogueRunner::CompleteAction(const FGuid RequestId, const bool bSucceeded, const FText Error)
{
	FTerDialogueActionCompletion Completion; Completion.RequestId = RequestId; Completion.Error = Error;
	Completion.Status = bSucceeded ? ETerDialogueActionStatus::Completed : ETerDialogueActionStatus::Failed;
	return CompleteActionWithResult(Completion);
}

void UTerDialogueRunner::StopDialogue()
{
	++SessionGeneration;
	const uint64 StoppingSession = SessionGeneration;
	CancelParallel();
	if (SessionGeneration != StoppingSession) { return; }
	CancelDispatchedActions();
	if (SessionGeneration != StoppingSession) { return; }
	ClearPendingTimers();
	if (PendingLoadHandle.IsValid())
	{
		PendingLoadHandle->CancelHandle();
		PendingLoadHandle.Reset();
	}
	Frames.Reset();
	RuntimeContext = nullptr;
	CompletedLaneResults.Reset();
	PendingNextNodeId = NAME_None;
	PendingSubDialoguePath.Reset();
	PendingSubDialogueReturnNodeId = NAME_None;
	PendingSnapshot = FTerDialogueSnapshot();
	bRestoringSnapshot = false;
	State = ETerDialogueRunnerState::Stopped;
	InvalidatePresentation();
}

FGuid UTerDialogueRunner::GetCurrentPresentationId() const
{
	if (!bLinePresentationSuppressed && CurrentLine.PresentationId.IsValid())
	{
		return CurrentLine.PresentationId;
	}
	if (State == ETerDialogueRunnerState::WaitingForChoice) { return CurrentChoices.PresentationId; }
	return FGuid();
}

bool UTerDialogueRunner::ClearTimedLine()
{
	if (!IsInGameThread() || !CurrentLine.PresentationId.IsValid()
		|| CurrentLine.AdvancePolicy != ETerDialogueAdvancePolicy::Timed || bLinePresentationSuppressed)
	{
		return false;
	}
	TStrongObjectPtr<UTerDialogueRunner> KeepAlive(this);

	// A waiting Line keeps its original graph deadline, but its text/audio retire immediately.
	if (!CurrentLine.bContinueImmediately)
	{
		bLinePresentationSuppressed = true;
		OnPresentationInvalidated.Broadcast(CurrentLine.PresentationId);
		return true;
	}

	const bool bFinishAfterClear = State == ETerDialogueRunnerState::WaitingForLineEnd;
	const uint64 ExpectedSession = SessionGeneration;
	InvalidatePresentation();
	if (bFinishAfterClear && ExpectedSession == SessionGeneration
		&& State == ETerDialogueRunnerState::WaitingForLineEnd)
	{
		CompleteDialogue();
	}
	return true;
}

void UTerDialogueRunner::InvalidatePresentation()
{
	const FGuid OldId = CurrentLine.PresentationId.IsValid() ? CurrentLine.PresentationId : CurrentChoices.PresentationId;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(LineTimer);
	}
	const bool bWasSuppressed = bLinePresentationSuppressed;
	bLinePresentationSuppressed = false;
	CurrentLine = FTerDialogueLineViewData();
	CurrentChoices = FTerDialogueChoiceSetViewData();
	if (OldId.IsValid() && !bWasSuppressed)
	{
		OnPresentationInvalidated.Broadcast(OldId);
	}
}

const FTerDialogueNodeData* UTerDialogueRunner::FindCurrentNode() const
{
	if (Frames.IsEmpty() || !Frames.Last().Script)
	{
		return nullptr;
	}
	const FName CurrentNodeId = Frames.Last().CurrentNodeId;
	return Frames.Last().Script->Nodes.FindByPredicate(
		[CurrentNodeId](const FTerDialogueNodeData& Node) { return Node.NodeId == CurrentNodeId; });
}

bool UTerDialogueRunner::AdvanceUntilPresentation()
{
	if (bAdvancing)
	{
		bAdvanceRequested = true;
		return true;
	}
	TGuardValue<bool> AdvancingGuard(bAdvancing, true);
	bAdvanceRequested = false;
	for (int32 TransitionCount = 0; TransitionCount < MaxAutomaticTransitions; ++TransitionCount)
	{
		bAdvanceRequested = false;
		if (State == ETerDialogueRunnerState::Completed) { return true; }
		if (State == ETerDialogueRunnerState::WaitingForLineEnd)
		{
			return true;
		}
		if (State == ETerDialogueRunnerState::Stopped || State == ETerDialogueRunnerState::Failed) { return false; }
		const FTerDialogueNodeData* Node = FindCurrentNode();
		if (!Node)
		{
			return FailDialogue(LOCTEXT("NodeNotFound", "The current Dialogue node could not be found."));
		}
		if (!LaneBoundary.IsNone())
		{
			if (Frames.Num() == LaneFrameDepth && Node->NodeId == LaneBoundary)
			{ CompleteDialogue(); return true; }
			if (Node->Type == ETerDialogueNodeType::Line || Node->Type == ETerDialogueNodeType::Choice || Node->Type == ETerDialogueNodeType::SetUIVisibility)
			{ return FailDialogue(LOCTEXT("ParallelPresentation", "Parallel lanes cannot present Line/Choice or change UI visibility. Present after Join/Merge.")); }
			if (Frames.Num() == LaneFrameDepth && (Node->Type == ETerDialogueNodeType::End || Node->Type == ETerDialogueNodeType::Return))
			{ return FailDialogue(LOCTEXT("ParallelEarlyEnd", "A parallel lane ended before its configured Join/Merge.")); }
		}

		switch (Node->Type)
		{
		case ETerDialogueNodeType::Fork:
		case ETerDialogueNodeType::Parallel:
			if (!BeginParallel(*Node)) { return false; }
			if (State == ETerDialogueRunnerState::WaitingForJoin) { return true; }
			break;
		case ETerDialogueNodeType::Join:
		case ETerDialogueNodeType::Merge:
			return FailDialogue(LOCTEXT("UnscopedJoin", "Join/Merge must be reached by its owning Fork/Parallel lanes."));
		case ETerDialogueNodeType::Entry:
			Frames.Last().CurrentNodeId = Node->NextNodeId;
			break;
		case ETerDialogueNodeType::Line:
			if (!IsUIVisible() && Node->AdvancePolicy == ETerDialogueAdvancePolicy::Manual)
			{ return FailDialogue(LOCTEXT("HiddenManualLine", "Hidden Dialogue UI cannot wait for manual Line input, including in a SubDialogue.")); }
			if (!PresentLine(*Node)) { return false; }
			if (!bAdvanceRequested) { return true; }
			bAdvanceRequested = false;
			break;
		case ETerDialogueNodeType::Choice:
			if (!IsUIVisible())
			{ return FailDialogue(LOCTEXT("HiddenChoice", "Hidden Dialogue UI cannot wait for Choice input, including in a SubDialogue.")); }
			if (!PresentChoices(*Node)) { return false; }
			if (!bAdvanceRequested) { return true; }
			bAdvanceRequested = false;
			break;
		case ETerDialogueNodeType::Branch:
		{
			FName Target = Node->DefaultNodeId;
			for (const FTerDialogueBranchCase& BranchCase : Node->BranchCases)
			{
				if (EvaluateCondition(BranchCase.Condition))
				{
					Target = BranchCase.TargetNodeId;
					break;
				}
			}
			Frames.Last().CurrentNodeId = Target;
			break;
		}
		case ETerDialogueNodeType::Jump:
			Frames.Last().CurrentNodeId = Node->JumpTargetNodeId;
			break;
		case ETerDialogueNodeType::SetUIVisibility:
		{
			if (IsCinematicOnly() && Node->bUIVisible)
			{ return FailDialogue(LOCTEXT("CinematicShowUI", "CinematicOnly cannot show Dialogue UI.")); }
			Frames.Last().bUIVisible = Node->bUIVisible;
			Frames.Last().CurrentNodeId = Node->NextNodeId;
			if (!PublishUIVisibility())
			{
				// A visibility listener may replace the session while the automatic loop is active.
				if (bAdvanceRequested && !Frames.IsEmpty() && State == ETerDialogueRunnerState::Idle) { bAdvanceRequested = false; break; }
				return false;
			}
			break;
		}
		case ETerDialogueNodeType::Delay:
		{
			if (!FMath::IsFinite(Node->DelaySeconds) || Node->DelaySeconds < 0.f)
			{ return FailDialogue(LOCTEXT("InvalidDelay", "Delay requires finite non-negative seconds.")); }
			if (Node->DelaySeconds == 0.f) { Frames.Last().CurrentNodeId = Node->NextNodeId; break; }
			UWorld* World = GetWorld();
			if (!World) { return FailDialogue(LOCTEXT("DelayWorldMissing", "Delay requires a World timer.")); }
			PendingNextNodeId = Node->NextNodeId;
			State = ETerDialogueRunnerState::WaitingForDelay;
			World->GetTimerManager().SetTimer(DelayTimer,
				FTimerDelegate::CreateUObject(this, &ThisClass::HandleDelayTimeout, SessionGeneration, Node->NodeId), Node->DelaySeconds, false);
			return true;
		}
		case ETerDialogueNodeType::Action:
		{
			if (Node->ActionTag.IsValid())
			{
				if (!DispatchMessageAction(*Node))
				{
					return false;
				}
				if (State == ETerDialogueRunnerState::WaitingForAction)
				{
					return true;
				}
				if (State == ETerDialogueRunnerState::Failed || State == ETerDialogueRunnerState::Stopped)
				{
					return false;
				}
				break;
			}
			UObject* Handler = RuntimeContext ? RuntimeContext->GetActionHandler() : nullptr;
			if (!Handler)
			{
				return FailDialogue(FText::Format(
					LOCTEXT("ActionHandlerMissing", "Action '{0}' has no registered handler."),
					FText::FromName(Node->ActionId)));
			}
			FText Error;
			PendingNextNodeId = Node->NextNodeId;
			PendingActionRequestId = FGuid::NewGuid();
			const FGuid ActionRequest = PendingActionRequestId;
			bPendingMessageAction = false;
			State = ETerDialogueRunnerState::WaitingForAction;
			const uint64 ActionSession = SessionGeneration;
			ETerDialogueActionResult Result;
			{
				TGuardValue<bool> DispatchGuard(bDispatchingLegacyAction, true);
				Result = ITerDialogueActionHandler::Execute_ExecuteDialogueAction(
					Handler, this, Node->ActionId, Node->ActionData, Error);
			}
			if (ActionSession != SessionGeneration) { break; }
			if (PendingActionRequestId != ActionRequest) { break; }
			if (Result == ETerDialogueActionResult::Failed)
			{
				return FailDialogue(Error.IsEmpty() ? LOCTEXT("ActionFailed", "The Dialogue action failed.") : Error);
			}
			if (Result == ETerDialogueActionResult::Pending)
			{
				if (State == ETerDialogueRunnerState::WaitingForAction)
				{
					UWorld* World = GetWorld();
					if (!World) { return FailDialogue(LOCTEXT("ActionTimerWorldMissing", "Asynchronous Dialogue actions require a World for their timeout.")); }
					World->GetTimerManager().SetTimer(ActionTimer,
						FTimerDelegate::CreateUObject(this, &ThisClass::HandleActionTimeout, ActionRequest), Node->ActionTimeoutSeconds, false);
					return true;
				}
				if (State == ETerDialogueRunnerState::Failed || State == ETerDialogueRunnerState::Stopped) { return false; }
				break;
			}
			if (Frames.IsEmpty()) { return false; }
			ClearPendingTimers(false);
			PendingNextNodeId = NAME_None;
			State = ETerDialogueRunnerState::Idle;
			Frames.Last().CurrentNodeId = Node->NextNodeId;
			break;
		}
		case ETerDialogueNodeType::SubDialogue:
			if (!EnterSubDialogue(*Node)) { return false; }
			if (State == ETerDialogueRunnerState::Loading) { return true; }
			break;
		case ETerDialogueNodeType::Return:
		case ETerDialogueNodeType::End:
			CompleteCurrentFrame();
			if (State == ETerDialogueRunnerState::Completed || State == ETerDialogueRunnerState::WaitingForLineEnd)
			{
				return true;
			}
			break;
		default:
			return FailDialogue(LOCTEXT("UnsupportedNode", "The Dialogue contains an unsupported node type."));
		}
	}
	return FailDialogue(LOCTEXT("TransitionLimit", "Dialogue exceeded the automatic transition limit."));
}

bool UTerDialogueRunner::PresentLine(const FTerDialogueNodeData& Node)
{
	FTerDialogueLineViewData View;
	FText Error;
	if (!BuildLineView(Node, Frames.Last().Script, RuntimeContext, View, Error)) { return FailDialogue(Error); }
	return PublishLine(View, Node.NextNodeId);
}

bool UTerDialogueRunner::BuildLineView(const FTerDialogueNodeData& Node, const UTerDialogueScriptDataAsset* Script, UTerDialogueContext* Context,
	FTerDialogueLineViewData& View, FText& Error) const
{
	TArray<FTerDialogueDiagnostic> Diagnostics;
	FText Content;
	if (!Context->FormatTextReference(Node.ContentText, Node.FormatBindings, Content, Diagnostics))
	{
		Error = Diagnostics.IsEmpty()
			? LOCTEXT("LineFormatFailed", "Dialogue line formatting failed.")
			: Diagnostics[0].Message;
		return false;
	}
	View.NodeId = Node.NodeId;
	View.DialogueId = Script->DialogueId;
	View.Presentation = Script->Presentation;
	View.PresentationData = Node.PresentationData;
	View.SpeakerId = Node.SpeakerId;
	View.SpeakerDisplayName = Node.SpeakerId.IsNone() ? FText() : FText::FromName(Node.SpeakerId);
	for (const UTerDialogueSpeakerDataAsset* Speaker : Script->SpeakerAssets)
	{
		if (Speaker && Speaker->SpeakerId == Node.SpeakerId)
		{
			FText Name;
			if (Speaker->DisplayNameText.TryResolve(Name) && !Name.IsEmpty()) { View.SpeakerDisplayName = Name; }
			break;
		}
	}
	View.Content = Content;
	View.EmotionTag = Node.EmotionTag;
	View.PresentationCueTag = Node.PresentationCueTag;
	View.VoiceAsset = Node.VoiceAsset;
	View.MinimumDisplaySeconds = Node.MinimumDisplaySeconds;
	View.AdvancePolicy = Node.AdvancePolicy;
	View.bContinueImmediately = Node.bContinueImmediately;
	return true;
}

bool UTerDialogueRunner::PublishLine(const FTerDialogueLineViewData& View, const FName NextNodeId)
{
	const uint64 ExpectedSession = SessionGeneration;
	InvalidatePresentation();
	if (ExpectedSession != SessionGeneration || Frames.IsEmpty())
	{
		return false;
	}

	CurrentLine = View;
	CurrentLine.PresentationId = FGuid::NewGuid();
	CurrentChoices = FTerDialogueChoiceSetViewData();
	if (View.bContinueImmediately)
	{
		Frames.Last().CurrentNodeId = NextNodeId;
		State = ETerDialogueRunnerState::Idle;
		bAdvanceRequested = true;
	}
	else
	{
		PendingNextNodeId = NextNodeId;
		State = ETerDialogueRunnerState::WaitingForContinue;
	}
	if (View.AdvancePolicy == ETerDialogueAdvancePolicy::Timed)
	{
		UWorld* World = GetWorld();
		if (!World)
		{
			return FailDialogue(LOCTEXT("TimerWorldMissing", "Timed Dialogue requires a World."));
		}
		const FTimerDelegate Timer = FTimerDelegate::CreateUObject(
			this, &ThisClass::HandleLineTimeout, SessionGeneration, CurrentLine.PresentationId);
		if (CurrentLine.MinimumDisplaySeconds > 0.0f)
		{ World->GetTimerManager().SetTimer(LineTimer, Timer, CurrentLine.MinimumDisplaySeconds, false); }
		else { LineTimer = World->GetTimerManager().SetTimerForNextTick(Timer); }
	}
	// A listener may advance/restart the runner; keep the event payload immutable.
	const FTerDialogueLineViewData Published = CurrentLine;
	OnLineReady.Broadcast(Published);
	return true;
}

bool UTerDialogueRunner::PresentChoices(const FTerDialogueNodeData& Node)
{
	FTerDialogueChoiceSetViewData View;
	FText Error;
	if (!BuildChoiceView(Node, Frames.Last().Script, RuntimeContext, View, Error)) { return FailDialogue(Error); }
	PublishChoices(View);
	return true;
}

bool UTerDialogueRunner::BuildChoiceView(const FTerDialogueNodeData& Node, const UTerDialogueScriptDataAsset* Script, UTerDialogueContext* Context,
	FTerDialogueChoiceSetViewData& View, FText& Error) const
{
	View.NodeId = Node.NodeId;
	View.DialogueId = Script->DialogueId;
	View.Presentation = Script->Presentation;
	for (const FTerDialogueChoice& Choice : Node.Choices)
	{
		TArray<FTerDialogueDiagnostic> Diagnostics;
		FText Label;
		if (!Context->FormatTextReference(Choice.LabelText, Choice.FormatBindings, Label, Diagnostics))
		{
			Error = Diagnostics.IsEmpty()
				? LOCTEXT("ChoiceFormatFailed", "Dialogue choice formatting failed.")
				: Diagnostics[0].Message;
			return false;
		}
		FTerDialogueChoiceViewData& ChoiceView = View.Choices.AddDefaulted_GetRef();
		ChoiceView.ChoiceId = Choice.ChoiceId;
		ChoiceView.Label = Label;
	}
	return true;
}

void UTerDialogueRunner::PublishChoices(const FTerDialogueChoiceSetViewData& View)
{
	if (CurrentLine.bContinueImmediately)
	{
		const uint64 ExpectedSession = SessionGeneration;
		InvalidatePresentation();
		if (ExpectedSession != SessionGeneration || Frames.IsEmpty())
		{
			return;
		}
	}

	CurrentChoices = View;
	CurrentChoices.PresentationId = FGuid::NewGuid();
	CurrentLine = FTerDialogueLineViewData();
	State = ETerDialogueRunnerState::WaitingForChoice;
	const FTerDialogueChoiceSetViewData Published = CurrentChoices;
	OnChoicesReady.Broadcast(Published);
}

bool UTerDialogueRunner::EvaluateCondition(const FTerDialogueCondition& Condition) const
{
	if (Condition.Source == ETerDialogueConditionSource::ActionResult)
	{
		const auto* Result = Frames.IsEmpty() ? nullptr : Frames.Last().Results.Find(Condition.Result.ResultKey);
		const bool bPassed = TerDialogueActionResults::Matches(Result, Condition.Result);
		return Condition.bNegate ? !bPassed : bPassed;
	}
	if (!RuntimeContext)
	{
		return false;
	}
	FGameplayTagContainer OwnedTags;
	if (Condition.Source == ETerDialogueConditionSource::DialogueContextTags)
	{
		OwnedTags = RuntimeContext->DialogueTags;
	}
	else
	{
		const AActor* TargetActor = RuntimeContext->GetTargetActor();
		UAbilitySystemComponent* AbilitySystem = TargetActor
			? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(TargetActor) : nullptr;
		if (!AbilitySystem)
		{
			return false;
		}
		AbilitySystem->GetOwnedGameplayTags(OwnedTags);
	}

	bool bPassed = false;
	if (Condition.TypeTag == TerDialogueTags::Condition_GameplayTag)
	{
		bPassed = OwnedTags.HasTag(Condition.ValueTag);
	}
	else if (Condition.TypeTag == TerDialogueTags::Condition_GameplayTagQuery)
	{
		bPassed = OwnedTags.HasAll(Condition.AllTags)
			&& (Condition.AnyTags.IsEmpty() || OwnedTags.HasAny(Condition.AnyTags))
			&& !OwnedTags.HasAny(Condition.NoneTags);
	}
	return Condition.bNegate ? !bPassed : bPassed;
}

bool UTerDialogueRunner::EnterSubDialogue(const FTerDialogueNodeData& Node)
{
	if (Frames.Num() >= 32)
	{
		return FailDialogue(LOCTEXT("CallDepthExceeded", "Sub-Dialogue exceeded the maximum call depth (32)."));
	}
	if (UTerDialogueScriptDataAsset* Loaded = Cast<UTerDialogueScriptDataAsset>(Node.SubDialogueAsset.ResolveObject()))
	{
		return PushSubDialogue(Loaded, Node.NextNodeId);
	}

	PendingSubDialoguePath = Node.SubDialogueAsset;
	PendingSubDialogueReturnNodeId = Node.NextNodeId;
	State = ETerDialogueRunnerState::Loading;
	PendingLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
		PendingSubDialoguePath,
		FStreamableDelegate::CreateUObject(this, &ThisClass::HandleSubDialogueLoaded, SessionGeneration));
	if (!PendingLoadHandle.IsValid())
	{
		return FailDialogue(LOCTEXT("SubDialogueLoadStartFailed", "Failed to start loading the SubDialogue."));
	}
	return true;
}

void UTerDialogueRunner::HandleSubDialogueLoaded(const uint64 ExpectedSession)
{
	if (ExpectedSession != SessionGeneration || State != ETerDialogueRunnerState::Loading)
	{
		return;
	}
	PendingLoadHandle.Reset();
	UTerDialogueScriptDataAsset* Loaded = Cast<UTerDialogueScriptDataAsset>(PendingSubDialoguePath.ResolveObject());
	if (!Loaded)
	{
		FailDialogue(LOCTEXT("SubDialogueLoadFailed", "Failed to load the SubDialogue asset."));
		return;
	}
	const FName ReturnNodeId = PendingSubDialogueReturnNodeId;
	PendingSubDialoguePath.Reset();
	PendingSubDialogueReturnNodeId = NAME_None;
	PushSubDialogue(Loaded, ReturnNodeId);
}

bool UTerDialogueRunner::PushSubDialogue(UTerDialogueScriptDataAsset* Script, const FName ReturnNodeId)
{
	FText Error;
	if (!Script->ValidateDialogue(Error, true, true, IsUIVisible()))
	{
		return FailDialogue(Error);
	}
	if (!IsCinematicOnly() && Script->ExecutionMode == ETerDialogueExecutionMode::CinematicOnly)
	{ return FailDialogue(LOCTEXT("MixedPresentationMode", "Start CinematicOnly as its own session, not from a visible Dialogue session.")); }
	if (IsCinematicOnly() && Script->Nodes.ContainsByPredicate([](const FTerDialogueNodeData& Node)
		{ return Node.Type == ETerDialogueNodeType::Choice || (Node.Type == ETerDialogueNodeType::Line && Node.AdvancePolicy == ETerDialogueAdvancePolicy::Manual)
			|| (Node.Type == ETerDialogueNodeType::SetUIVisibility && Node.bUIVisible); }))
	{ return FailDialogue(LOCTEXT("CinematicChildUI", "A CinematicOnly caller cannot enter a SubDialogue requiring visible UI or manual input.")); }
	FTerDialogueRuntimeFrame& Child = Frames.AddDefaulted_GetRef();
	Child.Script = Script;
	Child.CurrentNodeId = Script->EntryNodeId;
	Child.ReturnNodeId = ReturnNodeId;
	Child.bUIVisible = Frames[Frames.Num() - 2].bUIVisible;
	State = ETerDialogueRunnerState::Idle;
	return AdvanceUntilPresentation();
}

void UTerDialogueRunner::CompleteCurrentFrame()
{
	if (Frames.Num() <= 1)
	{
		CompleteDialogue();
		return;
	}
	const FName ReturnNodeId = Frames.Last().ReturnNodeId;
	const auto ChildResults = Frames.Last().Results;
	Frames.Pop();
	if (const auto* Caller = FindCurrentNode())
	{
		for (const auto& Export : Caller->SubDialogueResultExports)
		{
			Frames.Last().Results.Remove(Export.Value);
			Frames.Last().ProducedResultKeys.Remove(Export.Value);
			if (const auto* Result = ChildResults.Find(Export.Key)) { Frames.Last().Results.Add(Export.Value, *Result); Frames.Last().ProducedResultKeys.Add(Export.Value); }
		}
	}
	Frames.Last().CurrentNodeId = ReturnNodeId;
	PublishUIVisibility();
}

void UTerDialogueRunner::CompleteDialogue()
{
	if (CurrentLine.bContinueImmediately && CurrentLine.PresentationId.IsValid())
	{
		State = ETerDialogueRunnerState::WaitingForLineEnd;
		return;
	}

	CompletedLaneResults.Reset();
	if (!Frames.IsEmpty()) { for (const FName Key : Frames.Last().ProducedResultKeys) { if (const auto* Result = Frames.Last().Results.Find(Key)) { CompletedLaneResults.Add(Key, *Result); } } }
	const uint64 CompletingSession = SessionGeneration;
	CancelParallel();
	if (SessionGeneration != CompletingSession) { return; }
	ClearPendingTimers();
	Frames.Reset();
	State = ETerDialogueRunnerState::Completed;
	const uint64 ExpectedSession = SessionGeneration;
	InvalidatePresentation();
	if (ExpectedSession == SessionGeneration) { OnDialogueCompleted.Broadcast(); }
	if (ExpectedSession == SessionGeneration && OnLaneFinished.IsBound()) { OnLaneFinished.Execute(true, FText()); }
}

bool UTerDialogueRunner::FailDialogue(const FText& Error)
{
	const uint64 FailingSession = SessionGeneration;
	CancelParallel();
	if (SessionGeneration != FailingSession) { return false; }
	CancelDispatchedActions();
	if (SessionGeneration != FailingSession) { return false; }
	ClearPendingTimers();
	Frames.Reset();
	State = ETerDialogueRunnerState::Failed;
	const uint64 ExpectedSession = SessionGeneration;
	InvalidatePresentation();
	if (ExpectedSession == SessionGeneration) { OnDialogueFailed.Broadcast(Error); }
	if (ExpectedSession == SessionGeneration && OnLaneFinished.IsBound()) { OnLaneFinished.Execute(false, Error); }
	return false;
}

bool UTerDialogueRunner::CanContinue() const
{
	return State == ETerDialogueRunnerState::WaitingForContinue
		&& CurrentLine.AdvancePolicy == ETerDialogueAdvancePolicy::Manual;
}

void UTerDialogueRunner::ClearPendingTimers(bool bIncludeLine)
{
	if (UWorld* World = GetWorld())
	{
		if (bIncludeLine)
		{
			World->GetTimerManager().ClearTimer(LineTimer);
		}
		World->GetTimerManager().ClearTimer(ActionTimer);
		World->GetTimerManager().ClearTimer(DelayTimer);
	}
	PendingActionRequestId.Invalidate();
}

bool UTerDialogueRunner::IsCinematicOnly() const
{
	return Frames.ContainsByPredicate([](const FTerDialogueRuntimeFrame& Frame)
	{ return Frame.Script && Frame.Script->ExecutionMode == ETerDialogueExecutionMode::CinematicOnly; });
}

bool UTerDialogueRunner::IsUIVisible() const
{
	return !Frames.IsEmpty() && Frames.Last().bUIVisible && !IsCinematicOnly();
}

bool UTerDialogueRunner::PublishUIVisibility()
{
	const uint64 ExpectedSession = SessionGeneration;
	const bool bVisible = IsUIVisible();
	FText Error;
	const bool bApplied = !ApplyUIVisibility.IsBound() || ApplyUIVisibility.Execute(bVisible, Error);
	if (ExpectedSession != SessionGeneration || Frames.IsEmpty()) { return false; }
	if (!bApplied) { return FailDialogue(Error); }
	OnUIVisibilityChanged.Broadcast(bVisible);
	return ExpectedSession == SessionGeneration && !Frames.IsEmpty();
}

void UTerDialogueRunner::HandleDelayTimeout(const uint64 ExpectedSession, const FName ExpectedNode)
{
	if (ExpectedSession != SessionGeneration || State != ETerDialogueRunnerState::WaitingForDelay
		|| Frames.IsEmpty() || Frames.Last().CurrentNodeId != ExpectedNode) { return; }
	GetWorld()->GetTimerManager().ClearTimer(DelayTimer);
	Frames.Last().CurrentNodeId = PendingNextNodeId;
	PendingNextNodeId = NAME_None;
	State = ETerDialogueRunnerState::Idle;
	AdvanceUntilPresentation();
}

void UTerDialogueRunner::HandleLineTimeout(const uint64 ExpectedSession, const FGuid ExpectedPresentation)
{
	if (ExpectedSession != SessionGeneration || CurrentLine.PresentationId != ExpectedPresentation || Frames.IsEmpty())
	{
		return;
	}
	if (CurrentLine.bContinueImmediately)
	{
		ClearTimedLine();
		return;
	}
	if (State != ETerDialogueRunnerState::WaitingForContinue)
	{
		return;
	}
	Frames.Last().CurrentNodeId = PendingNextNodeId;
	PendingNextNodeId = NAME_None;
	State = ETerDialogueRunnerState::Idle;
	InvalidatePresentation();
	if (ExpectedSession == SessionGeneration) { AdvanceUntilPresentation(); }
}

bool UTerDialogueRunner::DispatchMessageAction(const FTerDialogueNodeData& Node)
{
	if (!UGameplayMessageSubsystem::HasInstance(this))
	{
		return FailDialogue(LOCTEXT("MessageWorldMissing", "Dialogue messages require a GameInstance World."));
	}
	FTerDialogueActionRequest Request;
	Request.Runner = this;
	Request.RequestId = FGuid::NewGuid();
	Request.NodeId = Node.NodeId;
	Request.TargetActor = RuntimeContext->GetTargetActor();
	Request.Parameters = Node.ActionData;
	Request.bWaitForCompletion = Node.ActionWaitPolicy == ETerDialogueActionWaitPolicy::WaitForCompletion;
	Request.ActionTag = Node.ActionTag;
	Request.Payload = Node.ActionPayload;
	Request.PayloadVersion = Node.ActionPayloadVersion;
	Request.bAllowSkip = Node.bAllowActionSkip;
	Request.bSkipFireAndForget = Node.bSkipFireAndForget;
	if (!Node.ResultKey.IsNone()) { Frames.Last().Results.Remove(Node.ResultKey); Frames.Last().ProducedResultKeys.Remove(Node.ResultKey); }
	FText DispatchError;
	if (PrepareMessageAction.IsBound() && !PrepareMessageAction.Execute(Request, DispatchError))
	{ return FailDialogue(DispatchError); }
	DispatchedActionIds.Add(Request.RequestId);
	if (Request.bWaitForCompletion)
	{
		PendingNextNodeId = Node.NextNodeId;
		PendingActionRequestId = Request.RequestId;
		bPendingMessageAction = true;
		State = ETerDialogueRunnerState::WaitingForAction;
		GetWorld()->GetTimerManager().SetTimer(ActionTimer,
			FTimerDelegate::CreateUObject(this, &ThisClass::HandleActionTimeout, Request.RequestId),
			Node.ActionTimeoutSeconds, false);
	}
	else
	{
		Frames.Last().CurrentNodeId = Node.NextNodeId;
		State = ETerDialogueRunnerState::Idle;
	}
	UGameplayMessageSubsystem::Get(this).BroadcastMessage(Node.ActionTag, Request);
	return true;
}

bool UTerDialogueRunner::CompleteMessageAction(const FGuid RequestId, const bool bSucceeded, const FText Error)
{
	return bPendingMessageAction && CompleteAction(RequestId, bSucceeded, Error);
}

void UTerDialogueRunner::CancelDispatchedActions()
{
	TArray<FGuid> Requests = MoveTemp(DispatchedActionIds);
	for (const FGuid Id : Requests) { OnMessageActionCancelled.Broadcast(Id); }
}

void UTerDialogueRunner::CancelParallel()
{
	ParallelGroup.Invalidate();
	// Retain all siblings across receiver callbacks (which may force GC or replace a session).
	TArray<TStrongObjectPtr<UTerDialogueRunner>> Children;
	for (UTerDialogueRunner* Child : ParallelRunners) { Children.Emplace(Child); }
	auto* Root = ParallelRoot.IsValid() ? ParallelRoot.Get() : this;
	Root->ActiveParallelLanes -= ParallelRunners.Num();
	ParallelRunners.Reset();
	FinishedLanes.Reset(); ParallelError = FText();
	for (const auto& Retained : Children)
	{
		UTerDialogueRunner* Child = Retained.Get();
		Child->OnLaneFinished.Unbind();
		if (Child->State != ETerDialogueRunnerState::Completed) { Child->StopDialogue(); }
	}
}

bool UTerDialogueRunner::BeginParallel(const FTerDialogueNodeData& Node)
{
	auto* Root = ParallelRoot.IsValid() ? ParallelRoot.Get() : this;
	if (ParallelDepth >= 16 || Node.ParallelTargets.Num() < 2 || Node.ParallelTargets.Num() > 16)
	{ return FailDialogue(LOCTEXT("ParallelLimit", "Parallel groups require 2-16 lanes and at most 16 nested groups.")); }
	if (Root->ActiveParallelLanes + Node.ParallelTargets.Num() > 64)
	{ return FailDialogue(LOCTEXT("ParallelBudget", "Dialogue exceeded the session-wide limit of 64 active parallel lanes.")); }
	const auto* Boundary = Frames.Last().Script->Nodes.FindByPredicate([&](const auto& Candidate) { return Candidate.NodeId == Node.JoinNodeId; });
	if (!Boundary || (Boundary->Type != ETerDialogueNodeType::Join && Boundary->Type != ETerDialogueNodeType::Merge))
	{ return FailDialogue(LOCTEXT("ParallelBoundary", "Fork/Parallel requires a Join/Merge boundary.")); }
	ParallelGroup = FGuid::NewGuid(); const FGuid Group = ParallelGroup;
	const uint64 ExpectedSession = SessionGeneration;
	bMergeFirst = Boundary->Type == ETerDialogueNodeType::Merge;
	PendingNextNodeId = Boundary->NextNodeId;
	FinishedLanes.Init(false, Node.ParallelTargets.Num());
	ParallelLaneNames = Node.ParallelTargets; WinningLane = INDEX_NONE;
	for (const FName LaneName : ParallelLaneNames)
	{
		for (auto It = Frames.Last().Results.CreateIterator(); It; ++It)
		{ if (It.Key().ToString().StartsWith(LaneName.ToString() + TEXT("."))) { Frames.Last().ProducedResultKeys.Remove(It.Key()); It.RemoveCurrent(); } }
	}
	State = ETerDialogueRunnerState::WaitingForJoin;
	// Build every lane before dispatch: synchronous completion must not skip later outputs.
	for (int32 Index = 0; Index < Node.ParallelTargets.Num(); ++Index)
	{
		UTerDialogueRunner* Child = NewObject<UTerDialogueRunner>(this);
		ParallelRunners.Add(Child);
		++Root->ActiveParallelLanes;
		Child->RuntimeContext = RuntimeContext; Child->Frames = Frames;
		Child->Frames.Last().ProducedResultKeys.Reset();
		Child->Frames.Last().CurrentNodeId = Node.ParallelTargets[Index];
		Child->LaneBoundary = Node.JoinNodeId; Child->LaneFrameDepth = Frames.Num();
		Child->ParallelDepth = ParallelDepth + 1;
		Child->ParallelRoot = Root;
		Child->PrepareMessageAction = PrepareMessageAction;
		Child->SkipActions = SkipActions;
		Child->OnMessageActionSettled.AddWeakLambda(this, [this](FGuid Id) { OnMessageActionSettled.Broadcast(Id); });
		Child->OnMessageActionCancelled.AddWeakLambda(this, [this](FGuid Id) { OnMessageActionCancelled.Broadcast(Id); });
		Child->OnLaneFinished.BindWeakLambda(this, [this, Group, Index](bool bSuccess, FText Error) { LaneFinished(Group, Index, bSuccess, Error); });
	}
	{
		TGuardValue<bool> Starting(bStartingParallel, true);
		const auto Children = ParallelRunners;
		for (UTerDialogueRunner* Child : Children)
		{
			if (ExpectedSession != SessionGeneration || ParallelGroup != Group) { return State != ETerDialogueRunnerState::Failed; }
			TStrongObjectPtr<UTerDialogueRunner> KeepAlive(Child);
			Child->AdvanceUntilPresentation();
		}
	}
	if (ExpectedSession == SessionGeneration && ParallelGroup == Group) { ResolveParallel(); }
	return State != ETerDialogueRunnerState::Failed && State != ETerDialogueRunnerState::Stopped;
}

void UTerDialogueRunner::LaneFinished(FGuid Group, int32 Lane, bool bSucceeded, FText Error)
{
	if (ParallelGroup != Group || State != ETerDialogueRunnerState::WaitingForJoin || !FinishedLanes.IsValidIndex(Lane) || FinishedLanes[Lane]) { return; }
	FinishedLanes[Lane] = true;
	if (bSucceeded && WinningLane == INDEX_NONE) { WinningLane = Lane; }
	if (!bSucceeded && ParallelError.IsEmpty()) { ParallelError = Error.IsEmpty() ? LOCTEXT("ParallelFailed", "A parallel lane failed.") : Error; }
	if (!bStartingParallel) { ResolveParallel(); }
}

void UTerDialogueRunner::ResolveParallel()
{
	if (State != ETerDialogueRunnerState::WaitingForJoin || !ParallelGroup.IsValid()) { return; }
	if (!ParallelError.IsEmpty()) { const FText Error = ParallelError; FailDialogue(Error); return; }
	const bool bFinished = bMergeFirst ? FinishedLanes.Contains(true) : !FinishedLanes.Contains(false);
	if (!bFinished) { return; }
	const uint64 ExpectedSession = SessionGeneration;
	const FName Next = PendingNextNodeId;
	for (int32 Lane = 0; Lane < ParallelRunners.Num(); ++Lane)
	{
		if (bMergeFirst && Lane != WinningLane) { continue; }
		for (const auto& Pair : ParallelRunners[Lane]->CompletedLaneResults)
		{
			const FName Key(*(ParallelLaneNames[Lane].ToString() + TEXT(".") + Pair.Key.ToString()));
			Frames.Last().Results.Add(Key, Pair.Value); Frames.Last().ProducedResultKeys.Add(Key);
		}
	}
	CancelParallel(); // Invalidates correlation before receiver cancellation can call back.
	if (ExpectedSession != SessionGeneration || Frames.IsEmpty() || State != ETerDialogueRunnerState::WaitingForJoin) { return; }
	Frames.Last().CurrentNodeId = Next; PendingNextNodeId = NAME_None;
	State = ETerDialogueRunnerState::Idle;
	AdvanceUntilPresentation();
}

void UTerDialogueRunner::HandleActionTimeout(const FGuid ExpectedRequest)
{
	FTerDialogueActionCompletion Completion; Completion.RequestId = ExpectedRequest;
	Completion.Status = ETerDialogueActionStatus::TimedOut;
	Completion.Error = LOCTEXT("ActionTimeout", "Dialogue Action timed out waiting for its completion receiver.");
	CompleteActionWithResult(Completion);
}

bool UTerDialogueRunner::GetActionResult(FName Key, FTerDialogueStoredActionResult& Result) const
{
	const auto* Found = Frames.IsEmpty() ? nullptr : Frames.Last().Results.Find(Key);
	if (!Found) { return false; } Result = *Found; return true;
}
bool UTerDialogueRunner::IsSkipScopeActive() const
{
	if (State == ETerDialogueRunnerState::WaitingForAction) { return true; }
	return State == ETerDialogueRunnerState::WaitingForJoin && ParallelRunners.ContainsByPredicate([](const auto& Child) { return Child && Child->IsSkipScopeActive(); });
}
bool UTerDialogueRunner::RequestActionSkip(bool bExplicitInput)
{ return IsInGameThread() && SkipActions.IsBound() && SkipActions.Execute(this, bExplicitInput); }

bool UTerDialogueRunner::CompleteActionWithResult(const FTerDialogueActionCompletion& Completion)
{
	if (!IsInGameThread() || !Completion.RequestId.IsValid() || Completion.RequestId != PendingActionRequestId
		|| State != ETerDialogueRunnerState::WaitingForAction || Frames.IsEmpty()) { return false; }
	const auto* Node = FindCurrentNode(); if (!Node || Node->Type != ETerDialogueNodeType::Action) { return false; }
	FTerDialogueStoredActionResult Result;
	Result.ActionTag = Node->ActionTag; Result.Status = Completion.Status; Result.OutcomeTag = Completion.OutcomeTag;
	Result.PayloadVersion = Completion.PayloadVersion; Result.Payload = Completion.Payload;
	FText Error;
	if (!TerDialogueActionResults::Validate(Node->ActionTag, Result, Error)) { return FailDialogue(Error); }
	if (Result.Status == ETerDialogueActionStatus::Cancelled) { return false; }
	const bool bFailed = Result.Status == ETerDialogueActionStatus::Failed || Result.Status == ETerDialogueActionStatus::TimedOut;
	if (bFailed && Node->ExecutionFailureTarget.IsNone()) { return FailDialogue(Completion.Error.IsEmpty() ? FText::FromString(TEXT("Action execution failed.")) : Completion.Error); }
	const FName Next = bFailed ? Node->ExecutionFailureTarget : PendingNextNodeId;
	const FName Key = Node->ResultKey;
	ClearPendingTimers(false);
	if (!Key.IsNone()) { Frames.Last().Results.Add(Key, MoveTemp(Result)); Frames.Last().ProducedResultKeys.Add(Key); }
	DispatchedActionIds.Remove(Completion.RequestId);
	const uint64 ExpectedSession = SessionGeneration;
	// Technical failure still asks the owner to clean up its live operation.
	if (bFailed) { OnMessageActionCancelled.Broadcast(Completion.RequestId); }
	else { OnMessageActionSettled.Broadcast(Completion.RequestId); }
	if (ExpectedSession != SessionGeneration || State != ETerDialogueRunnerState::WaitingForAction || Frames.IsEmpty()) { return false; }
	Frames.Last().CurrentNodeId = Next; PendingNextNodeId = NAME_None; bPendingMessageAction = false;
	State = ETerDialogueRunnerState::Idle;
	return AdvanceUntilPresentation();
}

#undef LOCTEXT_NAMESPACE
