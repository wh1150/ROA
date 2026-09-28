#include "NKMDialogueGraphEditorTypes.h"

#include "EdGraph/EdGraphPin.h"

#define LOCTEXT_NAMESPACE "NKMDialogueGraphEditorTypes"

namespace
{
	struct FNKMDialogueNodeLocalizationDisplay
	{
		FString Label;
		FLinearColor Color;
	};

	TMap<TWeakObjectPtr<UNKMDialogueEdGraphNode>, FNKMDialogueNodeLocalizationDisplay> GLocalizationDisplays;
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
	NormalizeChoiceIds();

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
	case ENKMDialogueNodeType::End:
		break;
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
			NormalizeChoiceIds();
		}
	}
}

FText UNKMDialogueEdGraphNode::GetNodeTitle(const ENodeTitleType::Type TitleType) const
{
	const FNKMDialogueNodeLocalizationDisplay* LocalizationDisplay =
		GLocalizationDisplays.Find(const_cast<UNKMDialogueEdGraphNode*>(this));
	if (NodeType == ENKMDialogueNodeType::Line && !SourceText.IsEmpty())
	{
		FString Preview = SourceText.Replace(TEXT("\r"), TEXT(" ")).Replace(TEXT("\n"), TEXT(" "));
		Preview = Preview.Left(48);
		return FText::Format(
			LOCTEXT("LineNodeTitle", "LINE - {0}\n{1}\n{2}\n{3}"),
			FText::FromName(SpeakerId),
			FText::FromName(NodeId),
			FText::FromString(Preview),
			LocalizationDisplay
				? FText::FromString(LocalizationDisplay->Label)
				: LOCTEXT("LocalizationStatusUnavailable", "Translation status unavailable"));
	}
	const FText NodeIdText = NodeId.IsNone() ? LOCTEXT("UnsetNodeId", "<NodeId not set>") : FText::FromName(NodeId);
	switch (NodeType)
	{
	case ENKMDialogueNodeType::Entry:
		return FText::Format(LOCTEXT("EntryNodeTitle", "ENTRY - start here\n{0}"), NodeIdText);
	case ENKMDialogueNodeType::Line:
		return FText::Format(LOCTEXT("EmptyLineNodeTitle", "LINE - dialogue beat\n{0}"), NodeIdText);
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
	case ENKMDialogueNodeType::End:
		return FText::Format(LOCTEXT("EndNodeTitle", "END - stop Dialogue\n{0}"), NodeIdText);
	}
	return NodeIdText;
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
	if (NodeType == ENKMDialogueNodeType::Branch)
	{
		NormalizeBranchCaseIds();
		ReconstructNode();
	}
	if (NodeType == ENKMDialogueNodeType::Choice)
	{
		NormalizeChoiceIds();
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

void UNKMDialogueEdGraphNode::NormalizeChoiceIds()
{
	TSet<FName> UsedChoiceIds;
	TSet<FName> UsedTextIds;
	for (int32 ChoiceIndex = 0; ChoiceIndex < Choices.Num(); ++ChoiceIndex)
	{
		FNKMDialogueEditorChoice& Choice = Choices[ChoiceIndex];
		int32 Suffix = ChoiceIndex + 1;
		while (Choice.ChoiceId.IsNone() || UsedChoiceIds.Contains(Choice.ChoiceId))
		{
			Choice.ChoiceId = FName(*FString::Printf(TEXT("Option.%02d"), Suffix++));
		}
		UsedChoiceIds.Add(Choice.ChoiceId);

		Suffix = ChoiceIndex + 1;
		while (Choice.TextId.IsNone() || UsedTextIds.Contains(Choice.TextId))
		{
			Choice.TextId = FName(*FString::Printf(TEXT("%s.Text.%02d"), *NodeId.ToString(), Suffix++));
		}
		UsedTextIds.Add(Choice.TextId);
	}
}

UEdGraphPin* UNKMDialogueEdGraphNode::GetInputPin() const
{
	return FindPin(InputPinName, EGPD_Input);
}

UEdGraphPin* UNKMDialogueEdGraphNode::GetOutputPin(const FName PinName) const
{
	return FindPin(PinName, EGPD_Output);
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
