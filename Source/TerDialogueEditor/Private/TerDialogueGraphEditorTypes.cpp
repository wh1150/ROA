#include "TerDialogueGraphEditorTypes.h"
#include "Internationalization/LocKeyFuncs.h"
#include "Dialogue/TerDialogueSettings.h"

#include "Dom/JsonObject.h"
#include "EdGraph/EdGraphPin.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

#define LOCTEXT_NAMESPACE "TerDialogueGraphEditorTypes"

namespace
{
	struct FTerDialogueNodeLocalizationDisplay
	{
		FString Label;
		FLinearColor Color;
	};

	TMap<TWeakObjectPtr<UTerDialogueEdGraphNode>, FTerDialogueNodeLocalizationDisplay> GLocalizationDisplays;

	FString MakeValidatorSafeNodeId(const FName NodeId)
	{
		TArray<FString> Segments;
		NodeId.ToString().ParseIntoArray(Segments, TEXT("."), false);
		for (FString& Segment : Segments)
		{
			if (!Segment.IsEmpty() && Segment[0] >= TEXT('0') && Segment[0] <= TEXT('9'))
			{
				Segment.InsertAt(0, TEXT('_'));
			}
		}
		return FString::Join(Segments, TEXT("."));
	}

	void SynchronizeFormatBindings(
		const FString& SourceText,
		TArray<FTerDialogueFormatBinding>& InOutBindings)
	{
		const FTextFormat Format = FTextFormat::FromString(SourceText);
		if (!Format.IsValid())
		{
			return;
		}

		TArray<FString> ArgumentNames;
		Format.GetFormatArgumentNames(ArgumentNames);
		TSet<FString, FLocKeySetFuncs> RequiredNames;
		for (const FString& ArgumentName : ArgumentNames)
		{
			RequiredNames.Add(ArgumentName);
		}

		InOutBindings.RemoveAll([&RequiredNames](const FTerDialogueFormatBinding& Binding)
		{
			return !RequiredNames.Contains(Binding.ArgumentName);
		});

		TSet<FString, FLocKeySetFuncs> ExistingNames;
		for (const FTerDialogueFormatBinding& Binding : InOutBindings)
		{
			ExistingNames.Add(Binding.ArgumentName);
		}
		for (const FString& ArgumentName : RequiredNames)
		{
			if (!ExistingNames.Contains(ArgumentName))
			{
				FTerDialogueFormatBinding& Binding = InOutBindings.AddDefaulted_GetRef();
				Binding.ArgumentName = ArgumentName;
			}
		}
		InOutBindings.Sort([](const FTerDialogueFormatBinding& A, const FTerDialogueFormatBinding& B)
		{
			return A.ArgumentName.Compare(B.ArgumentName, ESearchCase::CaseSensitive) < 0;
		});
	}

}

const FName UTerDialogueEdGraphNode::FlowPinCategory(TEXT("TerDialogueFlow"));
const FName UTerDialogueEdGraphNode::InputFlowPinSubCategory(TEXT("Input"));
const FName UTerDialogueEdGraphNode::NextFlowPinSubCategory(TEXT("Next"));
const FName UTerDialogueEdGraphNode::CaseFlowPinSubCategory(TEXT("ConditionCase"));
const FName UTerDialogueEdGraphNode::ChoiceFlowPinSubCategory(TEXT("PlayerChoice"));
const FName UTerDialogueEdGraphNode::DefaultFlowPinSubCategory(TEXT("ConditionDefault"));
const FName UTerDialogueEdGraphNode::JumpFlowPinSubCategory(TEXT("JumpTarget"));
const FName UTerDialogueEdGraphNode::InputPinName(TEXT("In"));
const FName UTerDialogueEdGraphNode::NextPinName(TEXT("Next"));
const FName UTerDialogueEdGraphNode::DefaultPinName(TEXT("Default"));
const FName UTerDialogueEdGraphNode::TargetPinName(TEXT("Target"));

FName UTerDialogueEdGraphNode::MakeCasePinName(const FName CaseId)
{
	return FName(*FString::Printf(TEXT("Case.%s"), *CaseId.ToString()));
}

FName UTerDialogueEdGraphNode::MakeChoicePinName(const FName ChoiceId)
{
	return FName(*FString::Printf(TEXT("Choice.%s"), *ChoiceId.ToString()));
}

FName UTerDialogueEdGraphNode::MakeChoiceTextId(const FName NodeId, const int32 Suffix)
{
	return NodeId.IsNone() || Suffix <= 0
		? NAME_None
		: FName(*FString::Printf(TEXT("%s.Text_%02d"), *MakeValidatorSafeNodeId(NodeId), Suffix));
}

bool UTerDialogueEdGraphNode::TryMigrateLegacyChoiceTextId(
	const FName NodeId,
	const FName TextId,
	FName& OutMigratedTextId)
{
	if (NodeId.IsNone() || TextId.IsNone())
	{
		return false;
	}

	const FString Value = TextId.ToString();
	const FString LegacyPrefix = NodeId.ToString() + TEXT(".Text.");
	const FString PreviousGeneratedPrefix = NodeId.ToString() + TEXT(".Text_");
	const FString* MatchedPrefix = Value.StartsWith(LegacyPrefix, ESearchCase::CaseSensitive)
		? &LegacyPrefix
		: Value.StartsWith(PreviousGeneratedPrefix, ESearchCase::CaseSensitive)
			? &PreviousGeneratedPrefix
			: nullptr;
	if (MatchedPrefix == nullptr)
	{
		return false;
	}

	const FString SuffixText = Value.RightChop(MatchedPrefix->Len());
	if (SuffixText.IsEmpty())
	{
		return false;
	}
	for (const TCHAR Character : SuffixText)
	{
		if (Character < TEXT('0') || Character > TEXT('9'))
		{
			return false;
		}
	}

	const int32 Suffix = FCString::Atoi(*SuffixText);
	if (Suffix <= 0)
	{
		return false;
	}
	OutMigratedTextId = MakeChoiceTextId(NodeId, Suffix);
	return !OutMigratedTextId.IsNone() && OutMigratedTextId != TextId;
}

bool UTerDialogueEdGraphNode::MigrateLegacyChoiceTextIdsInJson(
	const FString& SourceJson,
	FString& OutMigratedJson,
	int32& OutMigratedTextIdCount,
	FString& OutError)
{
	OutMigratedJson = SourceJson;
	OutMigratedTextIdCount = 0;
	OutError.Reset();

	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(SourceJson);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		OutError = TEXT("Dialogue source is not valid JSON.");
		return false;
	}

	const TArray<TSharedPtr<FJsonValue>>* Nodes = nullptr;
	if (!Root->TryGetArrayField(TEXT("nodes"), Nodes))
	{
		OutError = TEXT("Dialogue source has no nodes array.");
		return false;
	}

	for (const TSharedPtr<FJsonValue>& NodeValue : *Nodes)
	{
		const TSharedPtr<FJsonObject> Node = NodeValue.IsValid() ? NodeValue->AsObject() : nullptr;
		FString NodeType;
		FString NodeIdString;
		const TArray<TSharedPtr<FJsonValue>>* Choices = nullptr;
		if (Node.IsValid() && Node->TryGetStringField(TEXT("type"), NodeType) && NodeType == TEXT("Line"))
		{
			const TSharedPtr<FJsonObject>* Text = nullptr;
			FString Key;
			if (Node->TryGetObjectField(TEXT("text"), Text) && (*Text)->TryGetStringField(TEXT("textId"), Key))
			{
				// Only recognize the old auto-generated GUID form. Custom identities stay untouched.
				const int32 Dot = Key.Find(TEXT("."), ESearchCase::CaseSensitive, ESearchDir::FromEnd);
				const FString Token = Key.Mid(Dot + 1);
				FGuid Guid;
				if ((Key.StartsWith(TEXT("Text.")) || Key.StartsWith(TEXT("Node.")))
					&& Dot == 4 && Token.Len() == 32 && FGuid::ParseExact(Token, EGuidFormats::Digits, Guid)
					&& Token[0] >= TEXT('0') && Token[0] <= TEXT('9'))
				{
					(*Text)->SetStringField(TEXT("textId"), Key.Left(Dot + 1) + TEXT("G") + Token);
					++OutMigratedTextIdCount;
				}
			}
			continue;
		}
		if (!Node.IsValid()
			|| !Node->TryGetStringField(TEXT("type"), NodeType)
			|| NodeType != TEXT("Choice")
			|| !Node->TryGetStringField(TEXT("nodeId"), NodeIdString)
			|| !Node->TryGetArrayField(TEXT("choices"), Choices))
		{
			continue;
		}

		const FName NodeId(*NodeIdString);
		TSet<FName> ReservedCustomTextIds;
		for (const TSharedPtr<FJsonValue>& ChoiceValue : *Choices)
		{
			const TSharedPtr<FJsonObject> Choice = ChoiceValue.IsValid() ? ChoiceValue->AsObject() : nullptr;
			const TSharedPtr<FJsonObject>* Text = nullptr;
			FString TextIdString;
			if (!Choice.IsValid() || !Choice->TryGetObjectField(TEXT("text"), Text)
				|| !(*Text)->TryGetStringField(TEXT("textId"), TextIdString))
			{
				continue;
			}
			FName MigratedTextId;
			const FName TextId(*TextIdString);
			if (!TryMigrateLegacyChoiceTextId(NodeId, TextId, MigratedTextId))
			{
				ReservedCustomTextIds.Add(TextId);
			}
		}

		TSet<FName> UsedTextIds;
		for (int32 ChoiceIndex = 0; ChoiceIndex < Choices->Num(); ++ChoiceIndex)
		{
			const TSharedPtr<FJsonObject> Choice = (*Choices)[ChoiceIndex].IsValid()
				? (*Choices)[ChoiceIndex]->AsObject()
				: nullptr;
			const TSharedPtr<FJsonObject>* Text = nullptr;
			FString TextIdString;
			if (!Choice.IsValid() || !Choice->TryGetObjectField(TEXT("text"), Text)
				|| !(*Text)->TryGetStringField(TEXT("textId"), TextIdString))
			{
				continue;
			}

			const FName OriginalTextId(*TextIdString);
			FName MigratedTextId;
			if (TryMigrateLegacyChoiceTextId(NodeId, OriginalTextId, MigratedTextId))
			{
				int32 Suffix = ChoiceIndex + 1;
				while (ReservedCustomTextIds.Contains(MigratedTextId) || UsedTextIds.Contains(MigratedTextId))
				{
					MigratedTextId = MakeChoiceTextId(NodeId, Suffix++);
				}
				(*Text)->SetStringField(TEXT("textId"), MigratedTextId.ToString());
				UsedTextIds.Add(MigratedTextId);
				++OutMigratedTextIdCount;
			}
			else
			{
				UsedTextIds.Add(OriginalTextId);
			}
		}
	}

	if (OutMigratedTextIdCount == 0)
	{
		return true;
	}

	OutMigratedJson.Reset();
	const TSharedRef<TJsonWriter<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>> Writer =
		TJsonWriterFactory<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>::Create(&OutMigratedJson);
	if (!FJsonSerializer::Serialize(Root.ToSharedRef(), Writer))
	{
		OutError = TEXT("Failed to serialize migrated Dialogue JSON.");
		return false;
	}
	return true;
}

void UTerDialogueEdGraphNode::AllocateDefaultPins()
{
	if (NodeType == ETerDialogueNodeType::Branch && BranchCases.IsEmpty())
	{
		FTerDialogueEditorBranchCase& BranchCase = BranchCases.AddDefaulted_GetRef();
		BranchCase.CaseId = TEXT("Case.01");
	}
	if (NodeType == ETerDialogueNodeType::Choice && Choices.Num() < 2)
	{
		while (Choices.Num() < 2)
		{
			Choices.AddDefaulted();
		}
	}
	NormalizeBranchCaseIds();
	LegacyChoiceTextIdMigrationCount += NormalizeChoiceIds();

	if (NodeType != ETerDialogueNodeType::Entry)
	{
		UEdGraphPin* InputPin = CreatePin(EGPD_Input, FlowPinCategory, InputPinName);
		InputPin->PinType.PinSubCategory = InputFlowPinSubCategory;
		InputPin->PinFriendlyName = LOCTEXT("FlowInputLabel", "FLOW IN");
		InputPin->PinToolTip = LOCTEXT(
			"FlowInputTooltip",
			"Flow input. Drag a previous node's output pin here.").ToString();
	}
	auto CreateFlowOutput = [this](
		const FName PinName,
		const FName SubCategory,
		const FText& FriendlyName,
		const FText& Tooltip)
	{
		UEdGraphPin* Pin = CreatePin(EGPD_Output, FlowPinCategory, PinName);
		Pin->PinType.PinSubCategory = SubCategory;
		Pin->PinFriendlyName = FriendlyName;
		Pin->PinToolTip = Tooltip.ToString();
	};

	switch (NodeType)
	{
	case ETerDialogueNodeType::Entry:
	case ETerDialogueNodeType::Line:
	case ETerDialogueNodeType::Delay:
	case ETerDialogueNodeType::SetUIVisibility:
	case ETerDialogueNodeType::Join:
	case ETerDialogueNodeType::Merge:
	case ETerDialogueNodeType::Action:
	case ETerDialogueNodeType::SubDialogue:
		CreateFlowOutput(
			NextPinName,
			NextFlowPinSubCategory,
			LOCTEXT("NextFlowLabel", "NEXT FLOW"),
			LOCTEXT("NextFlowTooltip", "Sequential flow output. Connect it to the next node's FLOW IN pin."));
		break;
	case ETerDialogueNodeType::Fork:
	case ETerDialogueNodeType::Parallel:
		for (int32 Index = 0; Index < FMath::Clamp(ParallelLaneCount, 2, 16); ++Index)
		{ CreateFlowOutput(MakeParallelPinName(Index), NextFlowPinSubCategory, FText::FromString(FString::Printf(TEXT("LANE %d"), Index + 1)), LOCTEXT("LanePin", "Concurrent control-flow lane. Route it to the configured Join/Merge.")); }
		CreateFlowOutput(TEXT("JoinBoundary"), TEXT("ParallelBoundary"), LOCTEXT("BoundaryPin", "JOIN/MERGE BOUNDARY"), LOCTEXT("BoundaryPinHelp", "Configuration link, not another lane. Connect to the group's exclusive Join or Merge."));
		break;
	case ETerDialogueNodeType::Branch:
		for (int32 CaseIndex = 0; CaseIndex < BranchCases.Num(); ++CaseIndex)
		{
			const FTerDialogueEditorBranchCase& BranchCase = BranchCases[CaseIndex];
			const FString ConditionSummary = BranchCase.ConditionType == ETerDialogueEditorConditionType::GameplayTagQuery
				? TEXT("GameplayTagQuery")
				: (BranchCase.ConditionTag.IsValid() ? BranchCase.ConditionTag.ToString() : TEXT("condition not set"));
			CreateFlowOutput(
				MakeCasePinName(BranchCase.CaseId),
				CaseFlowPinSubCategory,
				FText::FromString(FString::Printf(
					TEXT("CASE %d - %s"), CaseIndex + 1, *BranchCase.CaseId.ToString())),
				FText::FromString(FString::Printf(
					TEXT("First-match route for %s."), *ConditionSummary)));
		}
		CreateFlowOutput(
			DefaultPinName,
			DefaultFlowPinSubCategory,
			LOCTEXT("DefaultFlowLabel", "DEFAULT - no case passed"),
			LOCTEXT("DefaultFlowTooltip", "Fallback route used only when no ordered case passes."));
		break;
	case ETerDialogueNodeType::Choice:
		for (int32 ChoiceIndex = 0; ChoiceIndex < Choices.Num(); ++ChoiceIndex)
		{
			const FTerDialogueEditorChoice& Choice = Choices[ChoiceIndex];
			CreateFlowOutput(
				MakeChoicePinName(Choice.ChoiceId),
				ChoiceFlowPinSubCategory,
				FText::FromString(FString::Printf(TEXT("CHOICE %d - %s"), ChoiceIndex + 1, *Choice.ChoiceId.ToString())),
				FText::FromString(Choice.SourceText.IsEmpty() ? TEXT("Player-selectable route.") : Choice.SourceText));
		}
		break;
	case ETerDialogueNodeType::Jump:
		CreateFlowOutput(
			TargetPinName,
			JumpFlowPinSubCategory,
			LOCTEXT("JumpFlowLabel", "JUMP TARGET - same Dialogue"),
			LOCTEXT("JumpFlowTooltip", "Immediately continues at a node in this same Dialogue. It does not start another Dialogue asset."));
		break;
	case ETerDialogueNodeType::Return:
	case ETerDialogueNodeType::End:
		break;
	}
}

void UTerDialogueEdGraphNode::ReconstructNode()
{
	Modify();
	UEdGraph* Graph = GetGraph();
	if (Graph)
	{
		Graph->Modify();
	}

	TArray<UEdGraphPin*> OldPins = MoveTemp(Pins);
	Pins.Reset();
	AllocateDefaultPins();

	for (UEdGraphPin* OldPin : OldPins)
	{
		if (!OldPin)
		{
			continue;
		}
		if (UEdGraphPin* NewPin = FindPin(OldPin->PinName, OldPin->Direction))
		{
			NewPin->MovePersistentDataFromOldPin(*OldPin);
		}
	}

	for (UEdGraphPin* OldPin : OldPins)
	{
		if (!OldPin)
		{
			continue;
		}
		OldPin->BreakAllPinLinks();
		OldPin->Modify();
		UEdGraphNode::DestroyPin(OldPin);
	}

	if (Graph)
	{
		Graph->NotifyGraphChanged();
	}
}

void UTerDialogueEdGraphNode::PostPlacedNewNode()
{
	Super::PostPlacedNewNode();
	if (SourceOrder != INDEX_NONE)
	{
		return;
	}

	if (UTerDialogueEdGraph* DialogueGraph = Cast<UTerDialogueEdGraph>(GetGraph()))
	{
		SourceOrder = DialogueGraph->AllocateSourceOrder();
		if (NodeId.IsNone())
		{
			const FString StableToken = FGuid::NewGuid().ToString(EGuidFormats::Digits);
			NodeId = FName(*FString::Printf(TEXT("Node.G%s"), *StableToken));
			if (NodeType == ETerDialogueNodeType::Line && TextId.IsNone())
			{
				TextId = FName(*FString::Printf(TEXT("Text.G%s"), *StableToken));
			}
		}
		if (NodeType == ETerDialogueNodeType::Branch && BranchCases.IsEmpty())
		{
			FTerDialogueEditorBranchCase& BranchCase = BranchCases.AddDefaulted_GetRef();
			BranchCase.CaseId = TEXT("Case.01");
		}
		if (NodeType == ETerDialogueNodeType::Choice && Choices.Num() < 2)
		{
			while (Choices.Num() < 2)
			{
				Choices.AddDefaulted();
			}
			LegacyChoiceTextIdMigrationCount += NormalizeChoiceIds();
		}
	}
}

FText UTerDialogueEdGraphNode::GetNodeTitle(const ENodeTitleType::Type TitleType) const
{
	const FTerDialogueNodeLocalizationDisplay* LocalizationDisplay =
		GLocalizationDisplays.Find(const_cast<UTerDialogueEdGraphNode*>(this));
	const FText NodeIdText = NodeId.IsNone() ? LOCTEXT("UnsetNodeId", "<NodeId not set>") : FText::FromName(NodeId);
	switch (NodeType)
	{
	case ETerDialogueNodeType::Entry:
		return FText::Format(LOCTEXT("EntryNodeTitle", "ENTRY - start here\n{0}"), NodeIdText);
	case ETerDialogueNodeType::Line:
		return FText::Format(
			LOCTEXT("LineNodeTitle", "LINE - {0}\n{1}\n{2}"),
			SpeakerId.IsNone() ? LOCTEXT("UnsetSpeakerId", "<Speaker not set>") : FText::FromName(SpeakerId),
			NodeIdText,
			LocalizationDisplay
				? FText::FromString(LocalizationDisplay->Label)
				: LOCTEXT("LocalizationStatusUnavailable", "Translation status unavailable"));
	case ETerDialogueNodeType::Branch:
		return FText::Format(
			LOCTEXT("BranchNodeTitle", "BRANCH - ordered automatic routes\n{0} cases + default\n{1}"),
			FText::AsNumber(BranchCases.Num()),
			NodeIdText);
	case ETerDialogueNodeType::Choice:
		return FText::Format(
			LOCTEXT("ChoiceNodeTitle", "CHOICE - player selection\n{0} options\n{1}\n{2}"),
			FText::AsNumber(Choices.Num()),
			NodeIdText,
			LocalizationDisplay
				? FText::FromString(LocalizationDisplay->Label)
				: LOCTEXT("ChoiceLocalizationStatusUnavailable", "Translation status unavailable"));
	case ETerDialogueNodeType::Jump:
		return FText::Format(LOCTEXT("JumpNodeTitle", "JUMP - same Dialogue\n{0}"), NodeIdText);
	case ETerDialogueNodeType::Action:
		return FText::Format(
			LOCTEXT("ActionNodeTitle", "ACTION - {0}\n{1}"),
			ActionId.IsNone() ? LOCTEXT("UnsetActionId", "<Action not set>") : FText::FromName(ActionId),
			NodeIdText);
	case ETerDialogueNodeType::SubDialogue:
		return FText::Format(
			LOCTEXT("SubDialogueNodeTitle", "SUB DIALOGUE\n{0}\n{1}"),
			SubDialogueAsset.IsValid() ? FText::FromString(SubDialogueAsset.GetAssetName()) : LOCTEXT("UnsetSubDialogue", "<Asset not set>"),
			NodeIdText);
	case ETerDialogueNodeType::Return:
		return FText::Format(LOCTEXT("ReturnNodeTitle", "RETURN - resume caller\n{0}"), NodeIdText);
	case ETerDialogueNodeType::End:
		return FText::Format(LOCTEXT("EndNodeTitle", "END - stop Dialogue\n{0}"), NodeIdText);
	case ETerDialogueNodeType::Delay:
		return FText::Format(LOCTEXT("DelayNodeTitle", "DELAY - {0}s\n{1}"), FText::AsNumber(DelaySeconds), NodeIdText);
	case ETerDialogueNodeType::Fork:
		return FText::Format(LOCTEXT("ForkNodeTitle", "FORK - {0} lanes\n{1}"), FText::AsNumber(ParallelLaneCount), NodeIdText);
	case ETerDialogueNodeType::Parallel:
		return FText::Format(LOCTEXT("ParallelNodeTitle", "PARALLEL - {0} lanes\n{1}"), FText::AsNumber(ParallelLaneCount), NodeIdText);
	case ETerDialogueNodeType::Join:
		return FText::Format(LOCTEXT("JoinNodeTitle", "JOIN - wait for ALL\n{0}"), NodeIdText);
	case ETerDialogueNodeType::Merge:
		return FText::Format(LOCTEXT("MergeNodeTitle", "MERGE - FIRST, cancel remaining\n{0}"), NodeIdText);
	case ETerDialogueNodeType::SetUIVisibility:
		return FText::Format(LOCTEXT("VisibilityNodeTitle", "UI - {0}\n{1}"), bUIVisible ? LOCTEXT("ShowUI", "SHOW") : LOCTEXT("HideUI", "HIDE"), NodeIdText);
	}
	return NodeIdText;
}

FText UTerDialogueEdGraphNode::GetNodeSourceText() const
{
	if (NodeType == ETerDialogueNodeType::Line)
	{
		return SourceText.IsEmpty()
			? LOCTEXT("LineSourceTextNotSet", "<Source Text not set>")
			: FText::FromString(SourceText);
	}
	if (NodeType == ETerDialogueNodeType::Choice)
	{
		FString ChoiceSourceText;
		for (int32 ChoiceIndex = 0; ChoiceIndex < Choices.Num(); ++ChoiceIndex)
		{
			if (!ChoiceSourceText.IsEmpty())
			{
				ChoiceSourceText += LINE_TERMINATOR;
			}
			ChoiceSourceText += FString::Printf(
				TEXT("%d. %s"),
				ChoiceIndex + 1,
				Choices[ChoiceIndex].SourceText.IsEmpty()
					? TEXT("<Source Text not set>")
					: *Choices[ChoiceIndex].SourceText);
		}
		return FText::FromString(ChoiceSourceText);
	}
	return FText::GetEmpty();
}

FText UTerDialogueEdGraphNode::GetTooltipText() const
{
	switch (NodeType)
	{
	case ETerDialogueNodeType::Entry:
		return LOCTEXT("EntryNodeTooltip", "The single starting point. Connect NEXT FLOW to the first executable node.");
	case ETerDialogueNodeType::Line:
		return LOCTEXT("LineNodeTooltip", "Shows one dialogue beat, then waits for Advance before following NEXT FLOW.");
	case ETerDialogueNodeType::Branch:
		return LOCTEXT("BranchNodeTooltip", "Evaluates cases from top to bottom and follows the first passing route, or DEFAULT when none pass. This is not a player choice node.");
	case ETerDialogueNodeType::Choice:
		return LOCTEXT("ChoiceNodeTooltip", "Presents localized options and waits for the player to select one route.");
	case ETerDialogueNodeType::Jump:
		return LOCTEXT("JumpNodeTooltip", "Immediately redirects execution to another node in this same Dialogue JSON. It never starts another Dialogue asset.");
	case ETerDialogueNodeType::Action:
		return LOCTEXT("ActionNodeTooltip", "Requests a registered gameplay action, then continues through NEXT FLOW.");
	case ETerDialogueNodeType::SubDialogue:
		return LOCTEXT("SubDialogueNodeTooltip", "Calls another compiled Dialogue asset, then continues through NEXT FLOW when it returns.");
	case ETerDialogueNodeType::Return:
		return LOCTEXT("ReturnNodeTooltip", "Returns from the current sub-dialogue to its caller.");
	case ETerDialogueNodeType::End:
		return LOCTEXT("EndNodeTooltip", "Ends the current Dialogue session.");
	case ETerDialogueNodeType::Delay:
		return LOCTEXT("DelayNodeTooltip", "Waits for game-time seconds, then continues through NEXT FLOW. Zero continues immediately.");
	case ETerDialogueNodeType::Fork:
	case ETerDialogueNodeType::Parallel:
		return LOCTEXT("ParallelTooltip", "Starts all lanes on the game thread. Use Action/Delay/Branch/SubDialogue; place Line/Choice after the boundary. Fork and Parallel are aliases.");
	case ETerDialogueNodeType::Join:
		return LOCTEXT("JoinTooltip", "AND barrier: resumes NEXT once all lanes in the owning group arrive.");
	case ETerDialogueNodeType::Merge:
		return LOCTEXT("MergeTooltip", "OR barrier: resumes NEXT once the first lane arrives, cancelling unfinished lane requests and timers. Any lane failure fails the group.");
	case ETerDialogueNodeType::SetUIVisibility:
		return LOCTEXT("VisibilityNodeTooltip", "Hides or restores Dialogue UI. Hidden manual Lines and Choices are invalid. SubDialogue restores caller visibility on return.");
	}
	return FText::GetEmpty();
}

FLinearColor UTerDialogueEdGraphNode::GetNodeTitleColor() const
{
	if (NodeType == ETerDialogueNodeType::Line || NodeType == ETerDialogueNodeType::Choice)
	{
		if (const FTerDialogueNodeLocalizationDisplay* Display =
			GLocalizationDisplays.Find(const_cast<UTerDialogueEdGraphNode*>(this)))
		{
			return Display->Color;
		}
	}
	switch (NodeType)
	{
	case ETerDialogueNodeType::Entry: return FLinearColor(0.12f, 0.55f, 0.20f);
	case ETerDialogueNodeType::Line: return FLinearColor(0.10f, 0.32f, 0.72f);
	case ETerDialogueNodeType::Choice: return FLinearColor(0.08f, 0.55f, 0.58f);
	case ETerDialogueNodeType::Branch: return FLinearColor(0.72f, 0.42f, 0.08f);
	case ETerDialogueNodeType::Jump: return FLinearColor(0.42f, 0.18f, 0.65f);
	case ETerDialogueNodeType::Action: return FLinearColor(0.65f, 0.28f, 0.08f);
	case ETerDialogueNodeType::SubDialogue: return FLinearColor(0.22f, 0.48f, 0.62f);
	case ETerDialogueNodeType::Return: return FLinearColor(0.48f, 0.22f, 0.55f);
	case ETerDialogueNodeType::End: return FLinearColor(0.62f, 0.10f, 0.12f);
	case ETerDialogueNodeType::Delay: return FLinearColor(0.38f, 0.42f, 0.68f);
	case ETerDialogueNodeType::Fork:
	case ETerDialogueNodeType::Parallel:
	case ETerDialogueNodeType::Join:
	case ETerDialogueNodeType::Merge: return FLinearColor(0.55f, 0.30f, 0.70f);
	case ETerDialogueNodeType::SetUIVisibility: return FLinearColor(0.20f, 0.60f, 0.45f);
	}
	return FLinearColor::Gray;
}

void UTerDialogueEdGraphNode::SetLocalizationStatus(
	UTerDialogueEdGraphNode* Node,
	const FString& Label,
	const FLinearColor& Color)
{
	if (Node)
	{
		GLocalizationDisplays.Add(Node, {Label, Color});
	}
}

void UTerDialogueEdGraphNode::ClearLocalizationStatus()
{
	GLocalizationDisplays.Reset();
}

void UTerDialogueEdGraphNode::AutowireNewNode(UEdGraphPin* FromPin)
{
	if (!FromPin || !GetSchema())
	{
		return;
	}
	for (UEdGraphPin* Pin : Pins)
	{
		if (Pin && Pin->Direction != FromPin->Direction
			&& GetSchema()->TryCreateConnection(FromPin, Pin))
		{
			break;
		}
	}
}

#if WITH_EDITOR
void UTerDialogueEdGraphNode::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);
	if (NodeType == ETerDialogueNodeType::Fork || NodeType == ETerDialogueNodeType::Parallel)
	{ ParallelLaneCount = FMath::Clamp(ParallelLaneCount, 2, 16); ReconstructNode(); }
	if (NodeType == ETerDialogueNodeType::Action && !ActionPayload.IsValid() && ActionParameters.IsEmpty()
		&& PropertyChangedEvent.GetPropertyName() == GET_MEMBER_NAME_CHECKED(UTerDialogueEdGraphNode, ActionTag))
	{
		if (const auto* Schema = GetDefault<UTerDialogueSettings>()->FindActionSchema(ActionTag))
		{ ActionPayload = Schema->DefaultPayload; ActionPayloadVersion = Schema->Version; }
	}
	if (NodeType == ETerDialogueNodeType::Line)
	{
		SynchronizeFormatBindings(SourceText, FormatBindings);
	}
	if (NodeType == ETerDialogueNodeType::Branch)
	{
		NormalizeBranchCaseIds();
		ReconstructNode();
	}
	if (NodeType == ETerDialogueNodeType::Choice)
	{
		for (FTerDialogueEditorChoice& Choice : Choices)
		{
			SynchronizeFormatBindings(Choice.SourceText, Choice.FormatBindings);
		}
		LegacyChoiceTextIdMigrationCount += NormalizeChoiceIds();
		ReconstructNode();
	}
	if (UEdGraph* Graph = GetGraph())
	{
		Graph->NotifyNodeChanged(this);
	}
}
#endif

void UTerDialogueEdGraphNode::UseRegisteredActionPayload()
{
	if (NodeType != ETerDialogueNodeType::Action) { return; }
	if (const auto* Schema = GetDefault<UTerDialogueSettings>()->FindActionSchema(ActionTag))
	{
		Modify();
		// Keep the address stable while StructUtils child property handles are alive.
		if (ActionPayload.IsValid() && ActionPayload.GetScriptStruct() == Schema->DefaultPayload.GetScriptStruct())
		{ ActionPayload.GetScriptStruct()->CopyScriptStruct(ActionPayload.GetMutableMemory(), Schema->DefaultPayload.GetMemory()); }
		else { ActionPayload = Schema->DefaultPayload; }
		ActionPayloadVersion = Schema->Version;
		if (UEdGraph* Graph = GetGraph()) { Graph->NotifyNodeChanged(this); }
	}
}

TArray<FString> UTerDialogueEdGraphNode::GetActionResultKeys() const
{
	TArray<FString> Keys;
	if (const auto* Graph = GetGraph())
	{
		for (const UEdGraphNode* Raw : Graph->Nodes)
		{
			if (const auto* Node = Cast<UTerDialogueEdGraphNode>(Raw))
			{
				if (!Node->ResultKey.IsNone()) { Keys.AddUnique(Node->ResultKey.ToString()); }
				for (const auto& Pair : Node->SubDialogueResultExports) { Keys.AddUnique(Pair.Value.ToString()); }
			}
		}
		auto Linked = [](const UTerDialogueEdGraphNode* Node, FName PinName) -> const UTerDialogueEdGraphNode*
		{ const auto* Pin = Node->FindPin(PinName); return Pin && !Pin->LinkedTo.IsEmpty() ? Cast<UTerDialogueEdGraphNode>(Pin->LinkedTo[0]->GetOwningNode()) : nullptr; };
		TFunction<void(const UTerDialogueEdGraphNode*, const FString&, int32)> CollectGroup;
		TSet<const UTerDialogueEdGraphNode*> ActiveGroups;
		CollectGroup = [&](const UTerDialogueEdGraphNode* Group, const FString& Prefix, int32 Depth)
		{
			if (Depth >= 16 || ActiveGroups.Contains(Group)) { return; }
			const auto* Boundary = Linked(Group, TEXT("JoinBoundary"));
			if (!Boundary) { return; }
			ActiveGroups.Add(Group);
			for (int32 Lane = 0; Lane < FMath::Clamp(Group->ParallelLaneCount, 2, 16); ++Lane)
			{
				const auto* Start = Linked(Group, MakeParallelPinName(Lane)); if (!Start) { continue; }
				const FString Scope = Prefix + Start->NodeId.ToString() + TEXT(".");
				TArray<const UTerDialogueEdGraphNode*> Pending{Start}; TSet<const UTerDialogueEdGraphNode*> Visited;
				while (!Pending.IsEmpty())
				{
					const auto* Node = Pending.Pop(EAllowShrinking::No);
					if (Node == Boundary || Visited.Contains(Node)) { continue; } Visited.Add(Node);
					if (!Node->ResultKey.IsNone()) { Keys.AddUnique(Scope + Node->ResultKey.ToString()); }
					for (const auto& Pair : Node->SubDialogueResultExports) { Keys.AddUnique(Scope + Pair.Value.ToString()); }
					if (Node->NodeType == ETerDialogueNodeType::Fork || Node->NodeType == ETerDialogueNodeType::Parallel)
					{
						CollectGroup(Node, Scope, Depth + 1);
						if (const auto* Join = Linked(Node, TEXT("JoinBoundary"))) { if (const auto* Next = Linked(Join, NextPinName)) { Pending.Add(Next); } }
						continue;
					}
					for (const auto* Pin : Node->Pins) { if (Pin->Direction == EGPD_Output) { for (const auto* Target : Pin->LinkedTo)
					{ if (const auto* Next = Cast<UTerDialogueEdGraphNode>(Target->GetOwningNode())) { Pending.Add(Next); } } } }
				}
			}
			ActiveGroups.Remove(Group);
		};
		for (const UEdGraphNode* Raw : Graph->Nodes) { if (const auto* Group = Cast<UTerDialogueEdGraphNode>(Raw);
			Group && (Group->NodeType == ETerDialogueNodeType::Fork || Group->NodeType == ETerDialogueNodeType::Parallel)) { CollectGroup(Group, FString(), 0); } }
	}
	Keys.Sort(); return Keys;
}
TArray<FString> UTerDialogueEdGraphNode::GetActionResultFields() const
{
	TArray<FString> Fields{TEXT("Status"), TEXT("OutcomeTag")};
	for (const auto& Case : BranchCases)
	{
		FGameplayTag Tag = Case.Result.ActionTag;
		if (const auto* Graph = GetGraph())
		{
			for (const UEdGraphNode* Raw : Graph->Nodes)
			{ if (const auto* Node = Cast<UTerDialogueEdGraphNode>(Raw); Node && !Node->ResultKey.IsNone()
				&& (Node->ResultKey == Case.Result.ResultKey || Case.Result.ResultKey.ToString().EndsWith(TEXT(".") + Node->ResultKey.ToString()))) { Tag = Node->ActionTag; } }
		}
		for (const auto& Field : TerDialogueActionResults::GetFields(Tag)) { Fields.AddUnique(Field); }
	}
	return Fields;
}

void UTerDialogueEdGraphNode::NormalizeBranchCaseIds()
{
	TSet<FName> UsedIds;
	for (int32 CaseIndex = 0; CaseIndex < BranchCases.Num(); ++CaseIndex)
	{
		FName& CaseId = BranchCases[CaseIndex].CaseId;
		if (!CaseId.IsNone() && !UsedIds.Contains(CaseId))
		{
			UsedIds.Add(CaseId);
			continue;
		}

		int32 Suffix = CaseIndex + 1;
		do
		{
			CaseId = FName(*FString::Printf(TEXT("Case.%02d"), Suffix++));
		}
		while (UsedIds.Contains(CaseId));
		UsedIds.Add(CaseId);
	}
}

int32 UTerDialogueEdGraphNode::NormalizeChoiceIds()
{
	int32 MigratedTextIdCount = 0;
	TSet<FName> UsedChoiceIds;
	TSet<FName> UsedTextIds;
	TSet<FName> ReservedCustomTextIds;
	for (const FTerDialogueEditorChoice& Choice : Choices)
	{
		FName MigratedTextId;
		if (!Choice.TextId.IsNone() && !TryMigrateLegacyChoiceTextId(NodeId, Choice.TextId, MigratedTextId))
		{
			ReservedCustomTextIds.Add(Choice.TextId);
		}
	}

	for (int32 ChoiceIndex = 0; ChoiceIndex < Choices.Num(); ++ChoiceIndex)
	{
		FTerDialogueEditorChoice& Choice = Choices[ChoiceIndex];
		int32 Suffix = ChoiceIndex + 1;
		while (Choice.ChoiceId.IsNone() || UsedChoiceIds.Contains(Choice.ChoiceId))
		{
			Choice.ChoiceId = FName(*FString::Printf(TEXT("Option.%02d"), Suffix++));
		}
		UsedChoiceIds.Add(Choice.ChoiceId);

		// Existing identities are migrated explicitly with PO/archive preservation, not on load.

		Suffix = ChoiceIndex + 1;
		while (Choice.TextId.IsNone() || UsedTextIds.Contains(Choice.TextId))
		{
			Choice.TextId = MakeChoiceTextId(NodeId, Suffix++);
			if (Choice.TextId.IsNone())
			{
				break;
			}
			if (ReservedCustomTextIds.Contains(Choice.TextId))
			{
				Choice.TextId = NAME_None;
			}
		}
		if (!Choice.TextId.IsNone())
		{
			UsedTextIds.Add(Choice.TextId);
		}
	}
	return MigratedTextIdCount;
}

UEdGraphPin* UTerDialogueEdGraphNode::GetInputPin() const
{
	return FindPin(InputPinName, EGPD_Input);
}

UEdGraphPin* UTerDialogueEdGraphNode::GetOutputPin(const FName PinName) const
{
	return FindPin(PinName, EGPD_Output);
}

void UTerDialogueEdGraphNode::RegenerateIdentity()
{
	const FString StableToken = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	NodeId = FName(*FString::Printf(TEXT("Node.G%s"), *StableToken));
	if (NodeType == ETerDialogueNodeType::Line)
	{
		TextId = FName(*FString::Printf(TEXT("Text.G%s"), *StableToken));
	}
	if (NodeType == ETerDialogueNodeType::Choice)
	{
		for (FTerDialogueEditorChoice& Choice : Choices)
		{
			Choice.TextId = NAME_None;
		}
		NormalizeChoiceIds();
	}
	CreateNewGuid();
}

void UTerDialogueEdGraphSchema::GetGraphContextActions(FGraphContextMenuBuilder& ContextMenuBuilder) const
{
	const UEnum* NodeTypeEnum = StaticEnum<ETerDialogueNodeType>();
	for (int64 Value = 0; NodeTypeEnum && Value < NodeTypeEnum->NumEnums() - 1; ++Value)
	{
		const ETerDialogueNodeType NodeType = static_cast<ETerDialogueNodeType>(Value);
		// Keep the serialized alias for existing graphs, but offer only Parallel for new nodes.
		if (NodeType == ETerDialogueNodeType::Fork) { continue; }
		FText Category;
		FText Tooltip;
		switch (NodeType)
		{
		case ETerDialogueNodeType::Entry:
		case ETerDialogueNodeType::End:
			Category = LOCTEXT("FlowBoundaryCategory", "Flow - Start and End");
			break;
		case ETerDialogueNodeType::Line:
		case ETerDialogueNodeType::Choice:
			Category = LOCTEXT("PresentationCategory", "Presentation");
			break;
		case ETerDialogueNodeType::Branch:
		case ETerDialogueNodeType::Jump:
		case ETerDialogueNodeType::Action:
		case ETerDialogueNodeType::SubDialogue:
		case ETerDialogueNodeType::Return:
		case ETerDialogueNodeType::Delay:
		case ETerDialogueNodeType::SetUIVisibility:
		case ETerDialogueNodeType::Fork:
		case ETerDialogueNodeType::Parallel:
		case ETerDialogueNodeType::Join:
		case ETerDialogueNodeType::Merge:
			Category = LOCTEXT("ControlFlowCategory", "Control Flow");
			break;
		}
		switch (NodeType)
		{
		case ETerDialogueNodeType::Entry: Tooltip = LOCTEXT("AddEntryTooltip", "Add the single Dialogue start node."); break;
		case ETerDialogueNodeType::Line: Tooltip = LOCTEXT("AddLineTooltip", "Add a visible dialogue beat that waits for player Advance."); break;
		case ETerDialogueNodeType::Choice: Tooltip = LOCTEXT("AddChoiceTooltip", "Add localized options that wait for a player selection."); break;
		case ETerDialogueNodeType::Branch: Tooltip = LOCTEXT("AddBranchTooltip", "Add an automatic condition split. Branch is not a player choice."); break;
		case ETerDialogueNodeType::Jump: Tooltip = LOCTEXT("AddJumpTooltip", "Add an immediate redirect within this same Dialogue JSON."); break;
		case ETerDialogueNodeType::Action: Tooltip = LOCTEXT("AddActionTooltip", "Add a registered gameplay action request."); break;
		case ETerDialogueNodeType::SubDialogue: Tooltip = LOCTEXT("AddSubDialogueTooltip", "Call another compiled Dialogue asset and resume afterward."); break;
		case ETerDialogueNodeType::Return: Tooltip = LOCTEXT("AddReturnTooltip", "Return from a sub-dialogue to its caller."); break;
		case ETerDialogueNodeType::End: Tooltip = LOCTEXT("AddEndTooltip", "Add a node that ends the current Dialogue."); break;
		case ETerDialogueNodeType::Delay: Tooltip = LOCTEXT("AddDelayTooltip", "Wait for game-time seconds before following NEXT."); break;
		case ETerDialogueNodeType::SetUIVisibility: Tooltip = LOCTEXT("AddVisibilityTooltip", "Hide or show the Dialogue UI, then follow NEXT."); break;
		case ETerDialogueNodeType::Fork:
		case ETerDialogueNodeType::Parallel: Tooltip = LOCTEXT("AddParallelTooltip", "Start concurrent lanes with a configured Join/Merge boundary."); break;
		case ETerDialogueNodeType::Join: Tooltip = LOCTEXT("AddJoinTooltip", "Wait for all concurrent lanes (AND)."); break;
		case ETerDialogueNodeType::Merge: Tooltip = LOCTEXT("AddMergeTooltip", "Wait for the first lane and cancel remaining lanes (OR)."); break;
		}
		TSharedPtr<FEdGraphSchemaAction_NewNode> Action = MakeShared<FEdGraphSchemaAction_NewNode>(
			Category,
			NodeTypeEnum->GetDisplayNameTextByValue(Value),
			Tooltip,
			0);
		UTerDialogueEdGraphNode* Template = NewObject<UTerDialogueEdGraphNode>(ContextMenuBuilder.OwnerOfTemporaries);
		Template->NodeType = NodeType;
		Action->NodeTemplate = Template;
		ContextMenuBuilder.AddAction(Action);
	}
}

const FPinConnectionResponse UTerDialogueEdGraphSchema::CanCreateConnection(
	const UEdGraphPin* A,
	const UEdGraphPin* B) const
{
	if (!A || !B || A->GetOwningNode() == B->GetOwningNode())
	{
		return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, LOCTEXT("InvalidConnection", "Invalid Dialogue connection."));
	}
	if (A->Direction == B->Direction || A->PinType.PinCategory != UTerDialogueEdGraphNode::FlowPinCategory
		|| B->PinType.PinCategory != UTerDialogueEdGraphNode::FlowPinCategory)
	{
		return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, LOCTEXT("DirectionMismatch", "Connect an output to an input."));
	}

	const UEdGraphPin* OutputPin = A->Direction == EGPD_Output ? A : B;
	if (OutputPin->PinType.PinSubCategory == FName(TEXT("ParallelBoundary")))
	{
		const UEdGraphPin* InputPin = OutputPin == A ? B : A;
		const auto* Boundary = Cast<UTerDialogueEdGraphNode>(InputPin->GetOwningNode());
		if (!Boundary || (Boundary->NodeType != ETerDialogueNodeType::Join && Boundary->NodeType != ETerDialogueNodeType::Merge))
		{ return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, LOCTEXT("BoundaryTypeRequired", "Configuration boundary must be a Join or Merge node.")); }
	}
	FText ResponseText = LOCTEXT("ReplaceConnection", "Connect flow to this node, replacing the previous target if necessary.");
	if (OutputPin->PinType.PinSubCategory == UTerDialogueEdGraphNode::CaseFlowPinSubCategory)
	{
		ResponseText = LOCTEXT("ConnectCaseFlow", "Connect this ordered condition case to the target node's FLOW IN.");
	}
	else if (OutputPin->PinType.PinSubCategory == UTerDialogueEdGraphNode::ChoiceFlowPinSubCategory)
	{
		ResponseText = LOCTEXT("ConnectChoiceFlow", "Connect this player choice to its target node.");
	}
	else if (OutputPin->PinName == UTerDialogueEdGraphNode::DefaultPinName)
	{
		ResponseText = LOCTEXT("ConnectDefaultFlow", "Connect the no-case-passed fallback to this node's FLOW IN.");
	}
	else if (OutputPin->PinName == UTerDialogueEdGraphNode::TargetPinName)
	{
		ResponseText = LOCTEXT("ConnectJumpFlow", "Jump immediately to this node within the same Dialogue.");
	}
	return FPinConnectionResponse(
		OutputPin == A ? CONNECT_RESPONSE_BREAK_OTHERS_A : CONNECT_RESPONSE_BREAK_OTHERS_B,
		ResponseText);
}

bool UTerDialogueEdGraphSchema::TryCreateConnection(UEdGraphPin* A, UEdGraphPin* B) const
{
	const bool bConnected = Super::TryCreateConnection(A, B);
	if (bConnected && A && A->GetOwningNode() && A->GetOwningNode()->GetGraph())
	{
		A->GetOwningNode()->GetGraph()->NotifyGraphChanged();
	}
	return bConnected;
}

FLinearColor UTerDialogueEdGraphSchema::GetPinTypeColor(const FEdGraphPinType& PinType) const
{
	if (PinType.PinCategory != UTerDialogueEdGraphNode::FlowPinCategory)
	{
		return FLinearColor::Gray;
	}
	if (PinType.PinSubCategory == UTerDialogueEdGraphNode::InputFlowPinSubCategory) return FLinearColor(0.30f, 0.65f, 1.00f);
	if (PinType.PinSubCategory == UTerDialogueEdGraphNode::CaseFlowPinSubCategory) return FLinearColor(0.20f, 0.85f, 0.30f);
	if (PinType.PinSubCategory == UTerDialogueEdGraphNode::ChoiceFlowPinSubCategory) return FLinearColor(0.12f, 0.85f, 0.85f);
	if (PinType.PinSubCategory == UTerDialogueEdGraphNode::DefaultFlowPinSubCategory) return FLinearColor(0.95f, 0.55f, 0.15f);
	if (PinType.PinSubCategory == UTerDialogueEdGraphNode::JumpFlowPinSubCategory) return FLinearColor(0.75f, 0.35f, 1.00f);
	return FLinearColor(0.35f, 0.75f, 1.00f);
}

#undef LOCTEXT_NAMESPACE
