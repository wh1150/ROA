#include "Dialogue/TerDialogueRunner.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Dialogue/TerDialogueGameplayTags.h"
#include "Dialogue/TerDialogueScriptDataAsset.h"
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
	FTerDialogueRuntimeFrame& RootFrame = Frames.AddDefaulted_GetRef();
	RootFrame.Script = Script;
	RootFrame.CurrentNodeId = Script->EntryNodeId;
	State = ETerDialogueRunnerState::Idle;
	return AdvanceUntilPresentation();
}

bool UTerDialogueRunner::ContinueDialogue()
{
	if (State != ETerDialogueRunnerState::WaitingForContinue || Frames.IsEmpty())
	{
		return false;
	}
	Frames.Last().CurrentNodeId = PendingNextNodeId;
	PendingNextNodeId = NAME_None;
	return AdvanceUntilPresentation();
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
	CurrentChoices = FTerDialogueChoiceSetViewData();
	return AdvanceUntilPresentation();
}

bool UTerDialogueRunner::CompletePendingAction(const bool bSucceeded, const FText Error)
{
	if (State != ETerDialogueRunnerState::WaitingForAction || Frames.IsEmpty())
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

void UTerDialogueRunner::StopDialogue()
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
	CurrentLine = FTerDialogueLineViewData();
	CurrentChoices = FTerDialogueChoiceSetViewData();
	State = ETerDialogueRunnerState::Stopped;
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
	for (int32 TransitionCount = 0; TransitionCount < MaxAutomaticTransitions; ++TransitionCount)
	{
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
			return PresentLine(*Node);
		case ETerDialogueNodeType::Choice:
			return PresentChoices(*Node);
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
			UObject* Handler = RuntimeContext ? RuntimeContext->GetActionHandler() : nullptr;
			if (!Handler)
			{
				return FailDialogue(FText::Format(
					LOCTEXT("ActionHandlerMissing", "Action '{0}' has no registered handler."),
					FText::FromName(Node->ActionId)));
			}
			FText Error;
			const ETerDialogueActionResult Result = ITerDialogueActionHandler::Execute_ExecuteDialogueAction(
				Handler, this, Node->ActionId, Node->ActionData, Error);
			if (Result == ETerDialogueActionResult::Failed)
			{
				return FailDialogue(Error.IsEmpty() ? LOCTEXT("ActionFailed", "The Dialogue action failed.") : Error);
			}
			if (Result == ETerDialogueActionResult::Pending)
			{
				PendingNextNodeId = Node->NextNodeId;
				State = ETerDialogueRunnerState::WaitingForAction;
				return true;
			}
			Frames.Last().CurrentNodeId = Node->NextNodeId;
			break;
		}
		case ETerDialogueNodeType::SubDialogue:
			return EnterSubDialogue(*Node);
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
	TArray<FTerDialogueDiagnostic> Diagnostics;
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
	State = ETerDialogueRunnerState::WaitingForContinue;
	OnLineReady.Broadcast(CurrentLine);
	return true;
}

bool UTerDialogueRunner::PresentChoices(const FTerDialogueNodeData& Node)
{
	FTerDialogueChoiceSetViewData View;
	View.NodeId = Node.NodeId;
	for (const FTerDialogueChoice& Choice : Node.Choices)
	{
		TArray<FTerDialogueDiagnostic> Diagnostics;
		FText Label;
		if (!RuntimeContext->FormatTextReference(Choice.LabelText, Choice.FormatBindings, Label, Diagnostics))
		{
			return FailDialogue(Diagnostics.IsEmpty()
				? LOCTEXT("ChoiceFormatFailed", "Dialogue choice formatting failed.")
				: Diagnostics[0].Message);
		}
		FTerDialogueChoiceViewData& ChoiceView = View.Choices.AddDefaulted_GetRef();
		ChoiceView.ChoiceId = Choice.ChoiceId;
		ChoiceView.Label = Label;
	}
	CurrentChoices = MoveTemp(View);
	State = ETerDialogueRunnerState::WaitingForChoice;
	OnChoicesReady.Broadcast(CurrentChoices);
	return true;
}

bool UTerDialogueRunner::EvaluateCondition(const FTerDialogueCondition& Condition) const
{
	if (!RuntimeContext || Condition.Source != ETerDialogueConditionSource::TargetPlayerASC)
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
	if (Condition.TypeTag == TerDialogueTags::Condition_GameplayTag)
	{
		bPassed = AbilitySystem->HasMatchingGameplayTag(Condition.ValueTag);
	}
	else if (Condition.TypeTag == TerDialogueTags::Condition_GameplayTagQuery)
	{
		FGameplayTagContainer OwnedTags;
		AbilitySystem->GetOwnedGameplayTags(OwnedTags);
		bPassed = OwnedTags.HasAll(Condition.AllTags)
			&& (Condition.AnyTags.IsEmpty() || OwnedTags.HasAny(Condition.AnyTags))
			&& !OwnedTags.HasAny(Condition.NoneTags);
	}
	return Condition.bNegate ? !bPassed : bPassed;
}

bool UTerDialogueRunner::EnterSubDialogue(const FTerDialogueNodeData& Node)
{
	if (UTerDialogueScriptDataAsset* Loaded = Cast<UTerDialogueScriptDataAsset>(Node.SubDialogueAsset.ResolveObject()))
	{
		FTerDialogueRuntimeFrame& Child = Frames.AddDefaulted_GetRef();
		Child.Script = Loaded;
		Child.CurrentNodeId = Loaded->EntryNodeId;
		Child.ReturnNodeId = Node.NextNodeId;
		return AdvanceUntilPresentation();
	}

	PendingSubDialoguePath = Node.SubDialogueAsset;
	PendingSubDialogueReturnNodeId = Node.NextNodeId;
	State = ETerDialogueRunnerState::Loading;
	PendingLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
		PendingSubDialoguePath,
		FStreamableDelegate::CreateUObject(this, &ThisClass::HandleSubDialogueLoaded));
	if (!PendingLoadHandle.IsValid())
	{
		return FailDialogue(LOCTEXT("SubDialogueLoadStartFailed", "Failed to start loading the SubDialogue."));
	}
	return true;
}

void UTerDialogueRunner::HandleSubDialogueLoaded()
{
	PendingLoadHandle.Reset();
	if (State != ETerDialogueRunnerState::Loading)
	{
		return;
	}
	UTerDialogueScriptDataAsset* Loaded = Cast<UTerDialogueScriptDataAsset>(PendingSubDialoguePath.ResolveObject());
	if (!Loaded)
	{
		FailDialogue(LOCTEXT("SubDialogueLoadFailed", "Failed to load the SubDialogue asset."));
		return;
	}
	FTerDialogueRuntimeFrame& Child = Frames.AddDefaulted_GetRef();
	Child.Script = Loaded;
	Child.CurrentNodeId = Loaded->EntryNodeId;
	Child.ReturnNodeId = PendingSubDialogueReturnNodeId;
	PendingSubDialoguePath.Reset();
	PendingSubDialogueReturnNodeId = NAME_None;
	AdvanceUntilPresentation();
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
	Frames.Reset();
	State = ETerDialogueRunnerState::Completed;
	OnDialogueCompleted.Broadcast();
}

bool UTerDialogueRunner::FailDialogue(const FText& Error)
{
	Frames.Reset();
	State = ETerDialogueRunnerState::Failed;
	OnDialogueFailed.Broadcast(Error);
	return false;
}

#undef LOCTEXT_NAMESPACE
