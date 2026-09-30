#include "Dialogue/NKMDialogueRunner.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Dialogue/NKMDialogueGameplayTags.h"
#include "Dialogue/NKMDialogueScriptDataAsset.h"
#include "Engine/AssetManager.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
#include "NKMLocalizationSubsystem.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(NKMDialogueRunner)

#define LOCTEXT_NAMESPACE "NKMDialogueRunner"

UNKMDialogueRunner* UNKMDialogueRunner::CreateDialogueRunner(UObject* WorldContextObject)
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
	return NewObject<UNKMDialogueRunner>(Outer);
}

UWorld* UNKMDialogueRunner::GetWorld() const
{
	return HasAnyFlags(RF_ClassDefaultObject) || !GetOuter() ? nullptr : GetOuter()->GetWorld();
}

bool UNKMDialogueRunner::StartDialogue(
	UNKMDialogueScriptDataAsset* Script,
	UNKMDialogueContext* Context)
{
	StopDialogue();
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
	FNKMDialogueRuntimeFrame& RootFrame = Frames.AddDefaulted_GetRef();
	RootFrame.Script = Script;
	RootFrame.CurrentNodeId = Script->EntryNodeId;
	State = ENKMDialogueRunnerState::Idle;
	return AdvanceUntilPresentation();
}

bool UNKMDialogueRunner::ContinueDialogue()
{
	if (State != ENKMDialogueRunnerState::WaitingForContinue || Frames.IsEmpty())
	{
		return false;
	}
	Frames.Last().CurrentNodeId = PendingNextNodeId;
	PendingNextNodeId = NAME_None;
	return AdvanceUntilPresentation();
}

bool UNKMDialogueRunner::SelectChoice(const FName ChoiceId)
{
	if (State != ENKMDialogueRunnerState::WaitingForChoice || Frames.IsEmpty())
	{
		return false;
	}
	const FNKMDialogueNodeData* Node = FindCurrentNode();
	if (!Node || Node->Type != ENKMDialogueNodeType::Choice)
	{
		return FailDialogue(LOCTEXT("ChoiceStateInvalid", "The active Dialogue choice is no longer valid."));
	}
	const FNKMDialogueChoice* Choice = Node->Choices.FindByPredicate(
		[ChoiceId](const FNKMDialogueChoice& Candidate) { return Candidate.ChoiceId == ChoiceId; });
	if (!Choice)
	{
		return false;
	}
	Frames.Last().CurrentNodeId = Choice->TargetNodeId;
	CurrentChoices = FNKMDialogueChoiceSetViewData();
	return AdvanceUntilPresentation();
}

bool UNKMDialogueRunner::CompletePendingAction(const bool bSucceeded, const FText Error)
{
	if (State != ENKMDialogueRunnerState::WaitingForAction || Frames.IsEmpty())
	{
		return false;
	}
	if (!bSucceeded)
	{
		return FailDialogue(Error.IsEmpty() ? LOCTEXT("ActionFailed", "The Dialogue action failed.") : Error);
	}
	Frames.Last().CurrentNodeId = PendingNextNodeId;
	PendingNextNodeId = NAME_None;
	return AdvanceUntilPresentation();
}

void UNKMDialogueRunner::StopDialogue()
{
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
	CurrentLine = FNKMDialogueLineViewData();
	CurrentChoices = FNKMDialogueChoiceSetViewData();
	State = ENKMDialogueRunnerState::Stopped;
}

const FNKMDialogueNodeData* UNKMDialogueRunner::FindCurrentNode() const
{
	if (Frames.IsEmpty() || !Frames.Last().Script)
	{
		return nullptr;
	}
	const FName CurrentNodeId = Frames.Last().CurrentNodeId;
	return Frames.Last().Script->Nodes.FindByPredicate(
		[CurrentNodeId](const FNKMDialogueNodeData& Node) { return Node.NodeId == CurrentNodeId; });
}

bool UNKMDialogueRunner::AdvanceUntilPresentation()
{
	for (int32 TransitionCount = 0; TransitionCount < MaxAutomaticTransitions; ++TransitionCount)
	{
		const FNKMDialogueNodeData* Node = FindCurrentNode();
		if (!Node)
		{
			return FailDialogue(LOCTEXT("NodeNotFound", "The current Dialogue node could not be found."));
		}

		switch (Node->Type)
		{
		case ENKMDialogueNodeType::Entry:
			Frames.Last().CurrentNodeId = Node->NextNodeId;
			break;
		case ENKMDialogueNodeType::Line:
			return PresentLine(*Node);
		case ENKMDialogueNodeType::Choice:
			return PresentChoices(*Node);
		case ENKMDialogueNodeType::Branch:
		{
			FName Target = Node->DefaultNodeId;
			for (const FNKMDialogueBranchCase& BranchCase : Node->BranchCases)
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
		case ENKMDialogueNodeType::Jump:
			Frames.Last().CurrentNodeId = Node->JumpTargetNodeId;
			break;
		case ENKMDialogueNodeType::Action:
		{
			UObject* Handler = RuntimeContext ? RuntimeContext->GetActionHandler() : nullptr;
			if (!Handler)
			{
				return FailDialogue(FText::Format(
					LOCTEXT("ActionHandlerMissing", "Action '{0}' has no registered handler."),
					FText::FromName(Node->ActionId)));
			}
			FText Error;
			const ENKMDialogueActionResult Result = INKMDialogueActionHandler::Execute_ExecuteDialogueAction(
				Handler, this, Node->ActionId, Node->ActionData, Error);
			if (Result == ENKMDialogueActionResult::Failed)
			{
				return FailDialogue(Error.IsEmpty() ? LOCTEXT("ActionFailed", "The Dialogue action failed.") : Error);
			}
			if (Result == ENKMDialogueActionResult::Pending)
			{
				PendingNextNodeId = Node->NextNodeId;
				State = ENKMDialogueRunnerState::WaitingForAction;
				return true;
			}
			Frames.Last().CurrentNodeId = Node->NextNodeId;
			break;
		}
		case ENKMDialogueNodeType::SubDialogue:
			return EnterSubDialogue(*Node);
		case ENKMDialogueNodeType::Return:
		case ENKMDialogueNodeType::End:
			CompleteCurrentFrame();
			if (State == ENKMDialogueRunnerState::Completed)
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

bool UNKMDialogueRunner::PresentLine(const FNKMDialogueNodeData& Node)
{
	TArray<FNKMDialogueDiagnostic> Diagnostics;
	FText Content;
	if (!RuntimeContext->FormatTextReference(Node.ContentText, Node.FormatBindings, Content, Diagnostics))
	{
		return FailDialogue(Diagnostics.IsEmpty()
			? LOCTEXT("LineFormatFailed", "Dialogue line formatting failed.")
			: Diagnostics[0].Message);
	}
	CurrentLine.NodeId = Node.NodeId;
	CurrentLine.SpeakerId = Node.SpeakerId;
	CurrentLine.Content = Content;
	CurrentLine.EmotionTag = Node.EmotionTag;
	CurrentLine.PresentationCueTag = Node.PresentationCueTag;
	CurrentLine.VoiceAsset = Node.VoiceAsset;
	CurrentLine.MinimumDisplaySeconds = Node.MinimumDisplaySeconds;
	PendingNextNodeId = Node.NextNodeId;
	State = ENKMDialogueRunnerState::WaitingForContinue;
	OnLineReady.Broadcast(CurrentLine);
	return true;
}

bool UNKMDialogueRunner::PresentChoices(const FNKMDialogueNodeData& Node)
{
	FNKMDialogueChoiceSetViewData View;
	View.NodeId = Node.NodeId;
	for (const FNKMDialogueChoice& Choice : Node.Choices)
	{
		TArray<FNKMDialogueDiagnostic> Diagnostics;
		FText Label;
		if (!RuntimeContext->FormatTextReference(Choice.LabelText, Choice.FormatBindings, Label, Diagnostics))
		{
			return FailDialogue(Diagnostics.IsEmpty()
				? LOCTEXT("ChoiceFormatFailed", "Dialogue choice formatting failed.")
				: Diagnostics[0].Message);
		}
		FNKMDialogueChoiceViewData& ChoiceView = View.Choices.AddDefaulted_GetRef();
		ChoiceView.ChoiceId = Choice.ChoiceId;
		ChoiceView.Label = Label;
	}
	CurrentChoices = MoveTemp(View);
	State = ENKMDialogueRunnerState::WaitingForChoice;
	OnChoicesReady.Broadcast(CurrentChoices);
	return true;
}

bool UNKMDialogueRunner::EvaluateCondition(const FNKMDialogueCondition& Condition) const
{
	if (!RuntimeContext || Condition.Source != ENKMDialogueConditionSource::TargetPlayerASC)
	{
		return false;
	}
	const AActor* TargetActor = RuntimeContext->GetTargetActor();
	UAbilitySystemComponent* AbilitySystem = TargetActor
		? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(TargetActor)
		: nullptr;
	if (!AbilitySystem)
	{
		return false;
	}

	bool bPassed = false;
	if (Condition.TypeTag == NKMDialogueTags::Condition_GameplayTag)
	{
		bPassed = AbilitySystem->HasMatchingGameplayTag(Condition.ValueTag);
	}
	else if (Condition.TypeTag == NKMDialogueTags::Condition_GameplayTagQuery)
	{
		FGameplayTagContainer OwnedTags;
		AbilitySystem->GetOwnedGameplayTags(OwnedTags);
		bPassed = OwnedTags.HasAll(Condition.AllTags)
			&& (Condition.AnyTags.IsEmpty() || OwnedTags.HasAny(Condition.AnyTags))
			&& !OwnedTags.HasAny(Condition.NoneTags);
	}
	return Condition.bNegate ? !bPassed : bPassed;
}

bool UNKMDialogueRunner::EnterSubDialogue(const FNKMDialogueNodeData& Node)
{
	if (UNKMDialogueScriptDataAsset* Loaded = Cast<UNKMDialogueScriptDataAsset>(Node.SubDialogueAsset.ResolveObject()))
	{
		FNKMDialogueRuntimeFrame& Child = Frames.AddDefaulted_GetRef();
		Child.Script = Loaded;
		Child.CurrentNodeId = Loaded->EntryNodeId;
		Child.ReturnNodeId = Node.NextNodeId;
		return AdvanceUntilPresentation();
	}

	PendingSubDialoguePath = Node.SubDialogueAsset;
	PendingSubDialogueReturnNodeId = Node.NextNodeId;
	State = ENKMDialogueRunnerState::Loading;
	PendingLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
		PendingSubDialoguePath,
		FStreamableDelegate::CreateUObject(this, &ThisClass::HandleSubDialogueLoaded));
	if (!PendingLoadHandle.IsValid())
	{
		return FailDialogue(LOCTEXT("SubDialogueLoadStartFailed", "Failed to start loading the SubDialogue."));
	}
	return true;
}

void UNKMDialogueRunner::HandleSubDialogueLoaded()
{
	PendingLoadHandle.Reset();
	if (State != ENKMDialogueRunnerState::Loading)
	{
		return;
	}
	UNKMDialogueScriptDataAsset* Loaded = Cast<UNKMDialogueScriptDataAsset>(PendingSubDialoguePath.ResolveObject());
	if (!Loaded)
	{
		FailDialogue(LOCTEXT("SubDialogueLoadFailed", "Failed to load the SubDialogue asset."));
		return;
	}
	FNKMDialogueRuntimeFrame& Child = Frames.AddDefaulted_GetRef();
	Child.Script = Loaded;
	Child.CurrentNodeId = Loaded->EntryNodeId;
	Child.ReturnNodeId = PendingSubDialogueReturnNodeId;
	PendingSubDialoguePath.Reset();
	PendingSubDialogueReturnNodeId = NAME_None;
	AdvanceUntilPresentation();
}

void UNKMDialogueRunner::CompleteCurrentFrame()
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

void UNKMDialogueRunner::CompleteDialogue()
{
	Frames.Reset();
	State = ENKMDialogueRunnerState::Completed;
	OnDialogueCompleted.Broadcast();
}

bool UNKMDialogueRunner::FailDialogue(const FText& Error)
{
	Frames.Reset();
	State = ENKMDialogueRunnerState::Failed;
	OnDialogueFailed.Broadcast(Error);
	return false;
}

#undef LOCTEXT_NAMESPACE
