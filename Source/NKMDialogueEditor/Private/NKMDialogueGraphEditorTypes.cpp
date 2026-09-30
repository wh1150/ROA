#include "NKMDialogueGraphEditorTypes.h"

#include "Dom/JsonObject.h"
#include "EdGraph/EdGraphPin.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

#define LOCTEXT_NAMESPACE "NKMDialogueGraphEditorTypes"

namespace
{
	struct FNKMDialogueNodeLocalizationDisplay
	{
		FString Label;
		FLinearColor Color;
	};

	TMap<TWeakObjectPtr<UNKMDialogueEdGraphNode>, FNKMDialogueNodeLocalizationDisplay> GLocalizationDisplays;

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
		TArray<FNKMDialogueFormatBinding>& InOutBindings)
	{
		const FTextFormat Format = FTextFormat::FromString(SourceText);
		if (!Format.IsValid())
		{
			return;
		}

		TArray<FString> ArgumentNames;
		Format.GetFormatArgumentNames(ArgumentNames);
		TSet<FName> RequiredNames;
		for (const FString& ArgumentName : ArgumentNames)
		{
			RequiredNames.Add(FName(*ArgumentName));
		}

		InOutBindings.RemoveAll([&RequiredNames](const FNKMDialogueFormatBinding& Binding)
		{
			return !RequiredNames.Contains(Binding.ArgumentName);
		});

		TSet<FName> ExistingNames;
		for (const FNKMDialogueFormatBinding& Binding : InOutBindings)
		{
			ExistingNames.Add(Binding.ArgumentName);
		}
		for (const FName ArgumentName : RequiredNames)
		{
			if (!ExistingNames.Contains(ArgumentName))
			{
				FNKMDialogueFormatBinding& Binding = InOutBindings.AddDefaulted_GetRef();
				Binding.ArgumentName = ArgumentName;
			}
		}
		InOutBindings.Sort([](const FNKMDialogueFormatBinding& A, const FNKMDialogueFormatBinding& B)
		{
			return A.ArgumentName.LexicalLess(B.ArgumentName);
		});
	}

}

const FName UNKMDialogueEdGraphNode::FlowPinCategory(TEXT("NKMDialogueFlow"));
const FName UNKMDialogueEdGraphNode::InputFlowPinSubCategory(TEXT("Input"));
const FName UNKMDialogueEdGraphNode::NextFlowPinSubCategory(TEXT("Next"));
const FName UNKMDialogueEdGraphNode::CaseFlowPinSubCategory(TEXT("ConditionCase"));
const FName UNKMDialogueEdGraphNode::ChoiceFlowPinSubCategory(TEXT("PlayerChoice"));
const FName UNKMDialogueEdGraphNode::DefaultFlowPinSubCategory(TEXT("ConditionDefault"));
const FName UNKMDialogueEdGraphNode::JumpFlowPinSubCategory(TEXT("JumpTarget"));
const FName UNKMDialogueEdGraphNode::InputPinName(TEXT("In"));
const FName UNKMDialogueEdGraphNode::NextPinName(TEXT("Next"));
const FName UNKMDialogueEdGraphNode::DefaultPinName(TEXT("Default"));
const FName UNKMDialogueEdGraphNode::TargetPinName(TEXT("Target"));

FName UNKMDialogueEdGraphNode::MakeCasePinName(const FName CaseId)
{
	return FName(*FString::Printf(TEXT("Case.%s"), *CaseId.ToString()));
}

FName UNKMDialogueEdGraphNode::MakeChoicePinName(const FName ChoiceId)
{
	return FName(*FString::Printf(TEXT("Choice.%s"), *ChoiceId.ToString()));
}

FName UNKMDialogueEdGraphNode::MakeChoiceTextId(const FName NodeId, const int32 Suffix)
{
	return NodeId.IsNone() || Suffix <= 0
		? NAME_None
		: FName(*FString::Printf(TEXT("%s.Text_%02d"), *MakeValidatorSafeNodeId(NodeId), Suffix));
}

bool UNKMDialogueEdGraphNode::TryMigrateLegacyChoiceTextId(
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

bool UNKMDialogueEdGraphNode::MigrateLegacyChoiceTextIdsInJson(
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

void UNKMDialogueEdGraphNode::AllocateDefaultPins()
{
	if (NodeType == ENKMDialogueNodeType::Branch && BranchCases.IsEmpty())
	{
		FNKMDialogueEditorBranchCase& BranchCase = BranchCases.AddDefaulted_GetRef();
		BranchCase.CaseId = TEXT("Case.01");
	}
	if (NodeType == ENKMDialogueNodeType::Choice && Choices.Num() < 2)
	{
		while (Choices.Num() < 2)
		{
			Choices.AddDefaulted();
		}
	}
	NormalizeBranchCaseIds();
	LegacyChoiceTextIdMigrationCount += NormalizeChoiceIds();

	if (NodeType != ENKMDialogueNodeType::Entry)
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
	case ENKMDialogueNodeType::Entry:
	case ENKMDialogueNodeType::Line:
	case ENKMDialogueNodeType::Action:
	case ENKMDialogueNodeType::SubDialogue:
		CreateFlowOutput(
			NextPinName,
			NextFlowPinSubCategory,
			LOCTEXT("NextFlowLabel", "NEXT FLOW"),
			LOCTEXT("NextFlowTooltip", "Sequential flow output. Connect it to the next node's FLOW IN pin."));
		break;
	case ENKMDialogueNodeType::Branch:
		for (int32 CaseIndex = 0; CaseIndex < BranchCases.Num(); ++CaseIndex)
		{
			const FNKMDialogueEditorBranchCase& BranchCase = BranchCases[CaseIndex];
			const FString ConditionSummary = BranchCase.ConditionType == ENKMDialogueEditorConditionType::GameplayTagQuery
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
	case ENKMDialogueNodeType::Choice:
		for (int32 ChoiceIndex = 0; ChoiceIndex < Choices.Num(); ++ChoiceIndex)
		{
			const FNKMDialogueEditorChoice& Choice = Choices[ChoiceIndex];
			CreateFlowOutput(
				MakeChoicePinName(Choice.ChoiceId),
				ChoiceFlowPinSubCategory,
				FText::FromString(FString::Printf(TEXT("CHOICE %d - %s"), ChoiceIndex + 1, *Choice.ChoiceId.ToString())),
				FText::FromString(Choice.SourceText.IsEmpty() ? TEXT("Player-selectable route.") : Choice.SourceText));
		}
		break;
	case ENKMDialogueNodeType::Jump:
		CreateFlowOutput(
			TargetPinName,
			JumpFlowPinSubCategory,
			LOCTEXT("JumpFlowLabel", "JUMP TARGET - same Dialogue"),
			LOCTEXT("JumpFlowTooltip", "Immediately continues at a node in this same Dialogue. It does not start another Dialogue asset."));
		break;
	case ENKMDialogueNodeType::Return:
	case ENKMDialogueNodeType::End:
		break;
	}
}

void UNKMDialogueEdGraphNode::ReconstructNode()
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

void UNKMDialogueEdGraphNode::PostPlacedNewNode()
{
	Super::PostPlacedNewNode();
	if (SourceOrder != INDEX_NONE)
	{
		return;
	}

	if (UNKMDialogueEdGraph* DialogueGraph = Cast<UNKMDialogueEdGraph>(GetGraph()))
	{
		SourceOrder = DialogueGraph->AllocateSourceOrder();
		if (NodeId.IsNone())
		{
			const FString StableToken = FGuid::NewGuid().ToString(EGuidFormats::Digits);
			NodeId = FName(*FString::Printf(TEXT("Node.%s"), *StableToken));
			if (NodeType == ENKMDialogueNodeType::Line && TextId.IsNone())
			{
				TextId = FName(*FString::Printf(TEXT("Text.%s"), *StableToken));
			}
		}
		if (NodeType == ENKMDialogueNodeType::Branch && BranchCases.IsEmpty())
		{
			FNKMDialogueEditorBranchCase& BranchCase = BranchCases.AddDefaulted_GetRef();
			BranchCase.CaseId = TEXT("Case.01");
		}
		if (NodeType == ENKMDialogueNodeType::Choice && Choices.Num() < 2)
		{
			while (Choices.Num() < 2)
			{
				Choices.AddDefaulted();
			}
			LegacyChoiceTextIdMigrationCount += NormalizeChoiceIds();
		}
	}
}

FText UNKMDialogueEdGraphNode::GetNodeTitle(const ENodeTitleType::Type TitleType) const
{
	const FNKMDialogueNodeLocalizationDisplay* LocalizationDisplay =
		GLocalizationDisplays.Find(const_cast<UNKMDialogueEdGraphNode*>(this));
	const FText NodeIdText = NodeId.IsNone() ? LOCTEXT("UnsetNodeId", "<NodeId not set>") : FText::FromName(NodeId);
	switch (NodeType)
	{
	case ENKMDialogueNodeType::Entry:
		return FText::Format(LOCTEXT("EntryNodeTitle", "ENTRY - start here\n{0}"), NodeIdText);
	case ENKMDialogueNodeType::Line:
		return FText::Format(
			LOCTEXT("LineNodeTitle", "LINE - {0}\n{1}\n{2}"),
			SpeakerId.IsNone() ? LOCTEXT("UnsetSpeakerId", "<Speaker not set>") : FText::FromName(SpeakerId),
			NodeIdText,
			LocalizationDisplay
				? FText::FromString(LocalizationDisplay->Label)
				: LOCTEXT("LocalizationStatusUnavailable", "Translation status unavailable"));
	case ENKMDialogueNodeType::Branch:
		return FText::Format(
			LOCTEXT("BranchNodeTitle", "BRANCH - ordered automatic routes\n{0} cases + default\n{1}"),
			FText::AsNumber(BranchCases.Num()),
			NodeIdText);
	case ENKMDialogueNodeType::Choice:
		return FText::Format(
			LOCTEXT("ChoiceNodeTitle", "CHOICE - player selection\n{0} options\n{1}\n{2}"),
			FText::AsNumber(Choices.Num()),
			NodeIdText,
			LocalizationDisplay
				? FText::FromString(LocalizationDisplay->Label)
				: LOCTEXT("ChoiceLocalizationStatusUnavailable", "Translation status unavailable"));
	case ENKMDialogueNodeType::Jump:
		return FText::Format(LOCTEXT("JumpNodeTitle", "JUMP - same Dialogue\n{0}"), NodeIdText);
	case ENKMDialogueNodeType::Action:
		return FText::Format(
			LOCTEXT("ActionNodeTitle", "ACTION - {0}\n{1}"),
			ActionId.IsNone() ? LOCTEXT("UnsetActionId", "<Action not set>") : FText::FromName(ActionId),
			NodeIdText);
	case ENKMDialogueNodeType::SubDialogue:
		return FText::Format(
			LOCTEXT("SubDialogueNodeTitle", "SUB DIALOGUE\n{0}\n{1}"),
			SubDialogueAsset.IsValid() ? FText::FromString(SubDialogueAsset.GetAssetName()) : LOCTEXT("UnsetSubDialogue", "<Asset not set>"),
			NodeIdText);
	case ENKMDialogueNodeType::Return:
		return FText::Format(LOCTEXT("ReturnNodeTitle", "RETURN - resume caller\n{0}"), NodeIdText);
	case ENKMDialogueNodeType::End:
		return FText::Format(LOCTEXT("EndNodeTitle", "END - stop Dialogue\n{0}"), NodeIdText);
	}
	return NodeIdText;
}

FText UNKMDialogueEdGraphNode::GetNodeSourceText() const
{
	if (NodeType == ENKMDialogueNodeType::Line)
	{
		return SourceText.IsEmpty()
			? LOCTEXT("LineSourceTextNotSet", "<Source Text not set>")
			: FText::FromString(SourceText);
	}
	if (NodeType == ENKMDialogueNodeType::Choice)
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

FText UNKMDialogueEdGraphNode::GetTooltipText() const
{
	switch (NodeType)
	{
	case ENKMDialogueNodeType::Entry:
		return LOCTEXT("EntryNodeTooltip", "The single starting point. Connect NEXT FLOW to the first executable node.");
	case ENKMDialogueNodeType::Line:
		return LOCTEXT("LineNodeTooltip", "Shows one dialogue beat, then waits for Advance before following NEXT FLOW.");
	case ENKMDialogueNodeType::Branch:
		return LOCTEXT("BranchNodeTooltip", "Evaluates cases from top to bottom and follows the first passing route, or DEFAULT when none pass. This is not a player choice node.");
	case ENKMDialogueNodeType::Choice:
		return LOCTEXT("ChoiceNodeTooltip", "Presents localized options and waits for the player to select one route.");
	case ENKMDialogueNodeType::Jump:
		return LOCTEXT("JumpNodeTooltip", "Immediately redirects execution to another node in this same Dialogue JSON. It never starts another Dialogue asset.");
	case ENKMDialogueNodeType::Action:
		return LOCTEXT("ActionNodeTooltip", "Requests a registered gameplay action, then continues through NEXT FLOW.");
	case ENKMDialogueNodeType::SubDialogue:
		return LOCTEXT("SubDialogueNodeTooltip", "Calls another compiled Dialogue asset, then continues through NEXT FLOW when it returns.");
	case ENKMDialogueNodeType::Return:
		return LOCTEXT("ReturnNodeTooltip", "Returns from the current sub-dialogue to its caller.");
	case ENKMDialogueNodeType::End:
		return LOCTEXT("EndNodeTooltip", "Ends the current Dialogue session.");
	}
	return FText::GetEmpty();
}

FLinearColor UNKMDialogueEdGraphNode::GetNodeTitleColor() const
{
	if (NodeType == ENKMDialogueNodeType::Line || NodeType == ENKMDialogueNodeType::Choice)
	{
		if (const FNKMDialogueNodeLocalizationDisplay* Display =
			GLocalizationDisplays.Find(const_cast<UNKMDialogueEdGraphNode*>(this)))
		{
			return Display->Color;
		}
	}
	switch (NodeType)
	{
	case ENKMDialogueNodeType::Entry: return FLinearColor(0.12f, 0.55f, 0.20f);
	case ENKMDialogueNodeType::Line: return FLinearColor(0.10f, 0.32f, 0.72f);
	case ENKMDialogueNodeType::Choice: return FLinearColor(0.08f, 0.55f, 0.58f);
	case ENKMDialogueNodeType::Branch: return FLinearColor(0.72f, 0.42f, 0.08f);
	case ENKMDialogueNodeType::Jump: return FLinearColor(0.42f, 0.18f, 0.65f);
	case ENKMDialogueNodeType::Action: return FLinearColor(0.65f, 0.28f, 0.08f);
	case ENKMDialogueNodeType::SubDialogue: return FLinearColor(0.22f, 0.48f, 0.62f);
	case ENKMDialogueNodeType::Return: return FLinearColor(0.48f, 0.22f, 0.55f);
	case ENKMDialogueNodeType::End: return FLinearColor(0.62f, 0.10f, 0.12f);
	}
	return FLinearColor::Gray;
}

void UNKMDialogueEdGraphNode::SetLocalizationStatus(
	UNKMDialogueEdGraphNode* Node,
	const FString& Label,
	const FLinearColor& Color)
{
	if (Node)
	{
		GLocalizationDisplays.Add(Node, {Label, Color});
	}
}

void UNKMDialogueEdGraphNode::ClearLocalizationStatus()
{
	GLocalizationDisplays.Reset();
}

void UNKMDialogueEdGraphNode::AutowireNewNode(UEdGraphPin* FromPin)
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
void UNKMDialogueEdGraphNode::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);
	if (NodeType == ENKMDialogueNodeType::Line)
	{
		SynchronizeFormatBindings(SourceText, FormatBindings);
	}
	if (NodeType == ENKMDialogueNodeType::Branch)
	{
		NormalizeBranchCaseIds();
		ReconstructNode();
	}
	if (NodeType == ENKMDialogueNodeType::Choice)
	{
		for (FNKMDialogueEditorChoice& Choice : Choices)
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

void UNKMDialogueEdGraphNode::NormalizeBranchCaseIds()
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

int32 UNKMDialogueEdGraphNode::NormalizeChoiceIds()
{
	int32 MigratedTextIdCount = 0;
	TSet<FName> UsedChoiceIds;
	TSet<FName> UsedTextIds;
	TSet<FName> ReservedCustomTextIds;
	for (const FNKMDialogueEditorChoice& Choice : Choices)
	{
		FName MigratedTextId;
		if (!Choice.TextId.IsNone() && !TryMigrateLegacyChoiceTextId(NodeId, Choice.TextId, MigratedTextId))
		{
			ReservedCustomTextIds.Add(Choice.TextId);
		}
	}

	for (int32 ChoiceIndex = 0; ChoiceIndex < Choices.Num(); ++ChoiceIndex)
	{
		FNKMDialogueEditorChoice& Choice = Choices[ChoiceIndex];
		int32 Suffix = ChoiceIndex + 1;
		while (Choice.ChoiceId.IsNone() || UsedChoiceIds.Contains(Choice.ChoiceId))
		{
			Choice.ChoiceId = FName(*FString::Printf(TEXT("Option.%02d"), Suffix++));
		}
		UsedChoiceIds.Add(Choice.ChoiceId);

		FName MigratedTextId;
		if (TryMigrateLegacyChoiceTextId(NodeId, Choice.TextId, MigratedTextId))
		{
			Choice.TextId = ReservedCustomTextIds.Contains(MigratedTextId)
				? NAME_None
				: MigratedTextId;
			++MigratedTextIdCount;
		}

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

UEdGraphPin* UNKMDialogueEdGraphNode::GetInputPin() const
{
	return FindPin(InputPinName, EGPD_Input);
}

UEdGraphPin* UNKMDialogueEdGraphNode::GetOutputPin(const FName PinName) const
{
	return FindPin(PinName, EGPD_Output);
}

void UNKMDialogueEdGraphNode::RegenerateIdentity()
{
	const FString StableToken = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	NodeId = FName(*FString::Printf(TEXT("Node.%s"), *StableToken));
	if (NodeType == ENKMDialogueNodeType::Line)
	{
		TextId = FName(*FString::Printf(TEXT("Text.%s"), *StableToken));
	}
	if (NodeType == ENKMDialogueNodeType::Choice)
	{
		for (FNKMDialogueEditorChoice& Choice : Choices)
		{
			Choice.TextId = NAME_None;
		}
		NormalizeChoiceIds();
	}
	CreateNewGuid();
}

void UNKMDialogueEdGraphSchema::GetGraphContextActions(FGraphContextMenuBuilder& ContextMenuBuilder) const
{
	const UEnum* NodeTypeEnum = StaticEnum<ENKMDialogueNodeType>();
	for (int64 Value = 0; NodeTypeEnum && Value < NodeTypeEnum->NumEnums() - 1; ++Value)
	{
		const ENKMDialogueNodeType NodeType = static_cast<ENKMDialogueNodeType>(Value);
		FText Category;
		FText Tooltip;
		switch (NodeType)
		{
		case ENKMDialogueNodeType::Entry:
		case ENKMDialogueNodeType::End:
			Category = LOCTEXT("FlowBoundaryCategory", "Flow - Start and End");
			break;
		case ENKMDialogueNodeType::Line:
		case ENKMDialogueNodeType::Choice:
			Category = LOCTEXT("PresentationCategory", "Presentation");
			break;
		case ENKMDialogueNodeType::Branch:
		case ENKMDialogueNodeType::Jump:
		case ENKMDialogueNodeType::Action:
		case ENKMDialogueNodeType::SubDialogue:
		case ENKMDialogueNodeType::Return:
			Category = LOCTEXT("ControlFlowCategory", "Control Flow");
			break;
		}
		switch (NodeType)
		{
		case ENKMDialogueNodeType::Entry: Tooltip = LOCTEXT("AddEntryTooltip", "Add the single Dialogue start node."); break;
		case ENKMDialogueNodeType::Line: Tooltip = LOCTEXT("AddLineTooltip", "Add a visible dialogue beat that waits for player Advance."); break;
		case ENKMDialogueNodeType::Choice: Tooltip = LOCTEXT("AddChoiceTooltip", "Add localized options that wait for a player selection."); break;
		case ENKMDialogueNodeType::Branch: Tooltip = LOCTEXT("AddBranchTooltip", "Add an automatic condition split. Branch is not a player choice."); break;
		case ENKMDialogueNodeType::Jump: Tooltip = LOCTEXT("AddJumpTooltip", "Add an immediate redirect within this same Dialogue JSON."); break;
		case ENKMDialogueNodeType::Action: Tooltip = LOCTEXT("AddActionTooltip", "Add a registered gameplay action request."); break;
		case ENKMDialogueNodeType::SubDialogue: Tooltip = LOCTEXT("AddSubDialogueTooltip", "Call another compiled Dialogue asset and resume afterward."); break;
		case ENKMDialogueNodeType::Return: Tooltip = LOCTEXT("AddReturnTooltip", "Return from a sub-dialogue to its caller."); break;
		case ENKMDialogueNodeType::End: Tooltip = LOCTEXT("AddEndTooltip", "Add a node that ends the current Dialogue."); break;
		}
		TSharedPtr<FEdGraphSchemaAction_NewNode> Action = MakeShared<FEdGraphSchemaAction_NewNode>(
			Category,
			NodeTypeEnum->GetDisplayNameTextByValue(Value),
			Tooltip,
			0);
		UNKMDialogueEdGraphNode* Template = NewObject<UNKMDialogueEdGraphNode>(ContextMenuBuilder.OwnerOfTemporaries);
		Template->NodeType = NodeType;
		Action->NodeTemplate = Template;
		ContextMenuBuilder.AddAction(Action);
	}
}

const FPinConnectionResponse UNKMDialogueEdGraphSchema::CanCreateConnection(
	const UEdGraphPin* A,
	const UEdGraphPin* B) const
{
	if (!A || !B || A->GetOwningNode() == B->GetOwningNode())
	{
		return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, LOCTEXT("InvalidConnection", "Invalid Dialogue connection."));
	}
	if (A->Direction == B->Direction || A->PinType.PinCategory != UNKMDialogueEdGraphNode::FlowPinCategory
		|| B->PinType.PinCategory != UNKMDialogueEdGraphNode::FlowPinCategory)
	{
		return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, LOCTEXT("DirectionMismatch", "Connect an output to an input."));
	}

	const UEdGraphPin* OutputPin = A->Direction == EGPD_Output ? A : B;
	FText ResponseText = LOCTEXT("ReplaceConnection", "Connect flow to this node, replacing the previous target if necessary.");
	if (OutputPin->PinType.PinSubCategory == UNKMDialogueEdGraphNode::CaseFlowPinSubCategory)
	{
		ResponseText = LOCTEXT("ConnectCaseFlow", "Connect this ordered condition case to the target node's FLOW IN.");
	}
	else if (OutputPin->PinType.PinSubCategory == UNKMDialogueEdGraphNode::ChoiceFlowPinSubCategory)
	{
		ResponseText = LOCTEXT("ConnectChoiceFlow", "Connect this player choice to its target node.");
	}
	else if (OutputPin->PinName == UNKMDialogueEdGraphNode::DefaultPinName)
	{
		ResponseText = LOCTEXT("ConnectDefaultFlow", "Connect the no-case-passed fallback to this node's FLOW IN.");
	}
	else if (OutputPin->PinName == UNKMDialogueEdGraphNode::TargetPinName)
	{
		ResponseText = LOCTEXT("ConnectJumpFlow", "Jump immediately to this node within the same Dialogue.");
	}
	return FPinConnectionResponse(
		OutputPin == A ? CONNECT_RESPONSE_BREAK_OTHERS_A : CONNECT_RESPONSE_BREAK_OTHERS_B,
		ResponseText);
}

bool UNKMDialogueEdGraphSchema::TryCreateConnection(UEdGraphPin* A, UEdGraphPin* B) const
{
	const bool bConnected = Super::TryCreateConnection(A, B);
	if (bConnected && A && A->GetOwningNode() && A->GetOwningNode()->GetGraph())
	{
		A->GetOwningNode()->GetGraph()->NotifyGraphChanged();
	}
	return bConnected;
}

FLinearColor UNKMDialogueEdGraphSchema::GetPinTypeColor(const FEdGraphPinType& PinType) const
{
	if (PinType.PinCategory != UNKMDialogueEdGraphNode::FlowPinCategory)
	{
		return FLinearColor::Gray;
	}
	if (PinType.PinSubCategory == UNKMDialogueEdGraphNode::InputFlowPinSubCategory) return FLinearColor(0.30f, 0.65f, 1.00f);
	if (PinType.PinSubCategory == UNKMDialogueEdGraphNode::CaseFlowPinSubCategory) return FLinearColor(0.20f, 0.85f, 0.30f);
	if (PinType.PinSubCategory == UNKMDialogueEdGraphNode::ChoiceFlowPinSubCategory) return FLinearColor(0.12f, 0.85f, 0.85f);
	if (PinType.PinSubCategory == UNKMDialogueEdGraphNode::DefaultFlowPinSubCategory) return FLinearColor(0.95f, 0.55f, 0.15f);
	if (PinType.PinSubCategory == UNKMDialogueEdGraphNode::JumpFlowPinSubCategory) return FLinearColor(0.75f, 0.35f, 1.00f);
	return FLinearColor(0.35f, 0.75f, 1.00f);
}

#undef LOCTEXT_NAMESPACE
