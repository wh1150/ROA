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
	State = ETerDialogueRunnerState::Idle;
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
	if (!IsInGameThread()) { return false; }
	if (!RequestId.IsValid() || RequestId != PendingActionRequestId
		|| State != ETerDialogueRunnerState::WaitingForAction || Frames.IsEmpty())
	{
		return false;
	}
	ClearPendingTimers();
	if (!bSucceeded)
	{
		return FailDialogue(Error.IsEmpty() ? LOCTEXT("ActionFailed", "The Dialogue action failed.") : Error);
	}
	Frames.Last().CurrentNodeId = PendingNextNodeId;
	PendingNextNodeId = NAME_None;
	State = ETerDialogueRunnerState::Idle;
	return AdvanceUntilPresentation();
}

void UTerDialogueRunner::StopDialogue()
{
	++SessionGeneration;
	ClearPendingTimers();
	if (PendingLoadHandle.IsValid())
	{
		PendingLoadHandle->CancelHandle();
		PendingLoadHandle.Reset();
	}
	Frames.Reset();
	RuntimeContext = nullptr;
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
	if (State == ETerDialogueRunnerState::WaitingForContinue) { return CurrentLine.PresentationId; }
	if (State == ETerDialogueRunnerState::WaitingForChoice) { return CurrentChoices.PresentationId; }
	return FGuid();
}

void UTerDialogueRunner::InvalidatePresentation()
{
	const FGuid OldId = CurrentLine.PresentationId.IsValid() ? CurrentLine.PresentationId : CurrentChoices.PresentationId;
	CurrentLine = FTerDialogueLineViewData();
	CurrentChoices = FTerDialogueChoiceSetViewData();
	if (OldId.IsValid()) { OnPresentationInvalidated.Broadcast(OldId); }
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
		if (State == ETerDialogueRunnerState::Stopped || State == ETerDialogueRunnerState::Failed) { return false; }
		const FTerDialogueNodeData* Node = FindCurrentNode();
		if (!Node)
		{
			return FailDialogue(LOCTEXT("NodeNotFound", "The current Dialogue node could not be found."));
		}

		switch (Node->Type)
		{
		case ETerDialogueNodeType::Entry:
			Frames.Last().CurrentNodeId = Node->NextNodeId;
			break;
		case ETerDialogueNodeType::Line:
			if (!PresentLine(*Node)) { return false; }
			if (!bAdvanceRequested) { return true; }
			bAdvanceRequested = false;
			break;
		case ETerDialogueNodeType::Choice:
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
			ClearPendingTimers();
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
			if (State == ETerDialogueRunnerState::Completed)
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
	return true;
}

bool UTerDialogueRunner::PublishLine(const FTerDialogueLineViewData& View, const FName NextNodeId)
{
	CurrentLine = View;
	CurrentLine.PresentationId = FGuid::NewGuid();
	CurrentChoices = FTerDialogueChoiceSetViewData();
	PendingNextNodeId = NextNodeId;
	State = ETerDialogueRunnerState::WaitingForContinue;
	if (View.AdvancePolicy == ETerDialogueAdvancePolicy::Timed)
	{
		UWorld* World = GetWorld();
		if (!World)
		{
			return FailDialogue(LOCTEXT("TimerWorldMissing", "Timed Dialogue requires a World."));
		}
		const FTimerDelegate Timer = FTimerDelegate::CreateUObject(this, &ThisClass::HandleLineTimeout, SessionGeneration, View.NodeId);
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
	CurrentChoices = View;
	CurrentChoices.PresentationId = FGuid::NewGuid();
	CurrentLine = FTerDialogueLineViewData();
	State = ETerDialogueRunnerState::WaitingForChoice;
	const FTerDialogueChoiceSetViewData Published = CurrentChoices;
	OnChoicesReady.Broadcast(Published);
}

bool UTerDialogueRunner::EvaluateCondition(const FTerDialogueCondition& Condition) const
{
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
	if (!Script->ValidateDialogue(Error))
	{
		return FailDialogue(Error);
	}
	FTerDialogueRuntimeFrame& Child = Frames.AddDefaulted_GetRef();
	Child.Script = Script;
	Child.CurrentNodeId = Script->EntryNodeId;
	Child.ReturnNodeId = ReturnNodeId;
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
	Frames.Pop();
	Frames.Last().CurrentNodeId = ReturnNodeId;
}

void UTerDialogueRunner::CompleteDialogue()
{
	ClearPendingTimers();
	Frames.Reset();
	State = ETerDialogueRunnerState::Completed;
	const uint64 ExpectedSession = SessionGeneration;
	InvalidatePresentation();
	if (ExpectedSession == SessionGeneration) { OnDialogueCompleted.Broadcast(); }
}

bool UTerDialogueRunner::FailDialogue(const FText& Error)
{
	ClearPendingTimers();
	Frames.Reset();
	State = ETerDialogueRunnerState::Failed;
	const uint64 ExpectedSession = SessionGeneration;
	InvalidatePresentation();
	if (ExpectedSession == SessionGeneration) { OnDialogueFailed.Broadcast(Error); }
	return false;
}

bool UTerDialogueRunner::CanContinue() const
{
	return State == ETerDialogueRunnerState::WaitingForContinue
		&& CurrentLine.AdvancePolicy == ETerDialogueAdvancePolicy::Manual;
}

void UTerDialogueRunner::ClearPendingTimers()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(LineTimer);
		World->GetTimerManager().ClearTimer(ActionTimer);
	}
	PendingActionRequestId.Invalidate();
}

void UTerDialogueRunner::HandleLineTimeout(const uint64 ExpectedSession, const FName ExpectedNode)
{
	if (ExpectedSession != SessionGeneration || State != ETerDialogueRunnerState::WaitingForContinue
		|| CurrentLine.NodeId != ExpectedNode || Frames.IsEmpty())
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

void UTerDialogueRunner::HandleActionTimeout(const FGuid ExpectedRequest)
{
	CompleteAction(ExpectedRequest, false,
		LOCTEXT("ActionTimeout", "Dialogue Action timed out waiting for its completion receiver."));
}

#undef LOCTEXT_NAMESPACE
