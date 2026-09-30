#include "Dialogue/NKMDialogueScriptDataAsset.h"

#include "Dialogue/NKMDialogueSpeakerDataAsset.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(NKMDialogueScriptDataAsset)

#define LOCTEXT_NAMESPACE "NKMDialogueScriptDataAsset"

namespace
{
	bool SetValidationError(FText& OutError, const FText& Error)
	{
		OutError = Error;
		return false;
	}

	bool ValidateFormatBindings(
		const TArray<FNKMDialogueFormatBinding>& Bindings,
		const FName OwnerId,
		FText& OutError)
	{
		TSet<FName> ArgumentNames;
		for (const FNKMDialogueFormatBinding& Binding : Bindings)
		{
			if (Binding.ArgumentName.IsNone() || Binding.ProviderId.IsNone() || Binding.ValueKey.IsNone())
			{
				return SetValidationError(OutError, FText::Format(
					LOCTEXT("InvalidFormatBinding", "Text '{0}' has an incomplete format argument binding."),
					FText::FromName(OwnerId)));
			}
			if (ArgumentNames.Contains(Binding.ArgumentName))
			{
				return SetValidationError(OutError, FText::Format(
					LOCTEXT("DuplicateFormatBinding", "Text '{0}' has duplicate format argument '{1}'."),
					FText::FromName(OwnerId), FText::FromName(Binding.ArgumentName)));
			}
			ArgumentNames.Add(Binding.ArgumentName);
		}
		return true;
	}
}

bool UNKMDialogueScriptDataAsset::ValidateDialogue(
	FText& OutError,
	const bool bValidateLocalization,
	const bool bRequireSpeakerAssets) const
{
	OutError = FText::GetEmpty();
	if (SchemaVersion < MinimumSupportedSchemaVersion || SchemaVersion > SupportedSchemaVersion)
	{
		return SetValidationError(OutError, FText::Format(
			LOCTEXT("UnsupportedSchema", "Dialogue schema version {0} is unsupported; expected {1}-{2}."),
			FText::AsNumber(SchemaVersion), FText::AsNumber(MinimumSupportedSchemaVersion),
			FText::AsNumber(SupportedSchemaVersion)));
	}
	if (DialogueId.IsNone() || EntryNodeId.IsNone() || Nodes.IsEmpty())
	{
		return SetValidationError(OutError,
			LOCTEXT("MissingIdentity", "Dialogue requires a DialogueId, EntryNodeId, and at least one node."));
	}

	TMap<FName, const FNKMDialogueNodeData*> NodesById;
	TSet<FName> TextIds;
	for (const FNKMDialogueNodeData& Node : Nodes)
	{
		if (Node.NodeId.IsNone())
		{
			return SetValidationError(OutError, LOCTEXT("MissingNodeId", "Dialogue contains a node without a NodeId."));
		}
		if (NodesById.Contains(Node.NodeId))
		{
			return SetValidationError(OutError, FText::Format(
				LOCTEXT("DuplicateNodeId", "Dialogue contains duplicate NodeId '{0}'."),
				FText::FromName(Node.NodeId)));
		}
		NodesById.Add(Node.NodeId, &Node);

		if (Node.Type == ENKMDialogueNodeType::Line)
		{
			if (Node.SpeakerId.IsNone() || Node.TextId.IsNone() || Node.NextNodeId.IsNone())
			{
				return SetValidationError(OutError, FText::Format(
					LOCTEXT("InvalidLine", "Line node '{0}' requires SpeakerId, TextId, and next target."),
					FText::FromName(Node.NodeId)));
			}
			if (TextIds.Contains(Node.TextId))
			{
				return SetValidationError(OutError, FText::Format(
					LOCTEXT("DuplicateTextId", "Dialogue contains duplicate TextId '{0}'."),
					FText::FromName(Node.TextId)));
			}
			TextIds.Add(Node.TextId);
			if (bValidateLocalization && !Node.ContentText.IsSet())
			{
				return SetValidationError(OutError, FText::Format(
					LOCTEXT("MissingTextReference", "Line node '{0}' has no localization reference."),
					FText::FromName(Node.NodeId)));
			}
			if (!ValidateFormatBindings(Node.FormatBindings, Node.TextId, OutError))
			{
				return false;
			}
		}
		else if (Node.Type == ENKMDialogueNodeType::Choice)
		{
			if (Node.Choices.Num() < 2)
			{
				return SetValidationError(OutError, FText::Format(
					LOCTEXT("InvalidChoice", "Choice node '{0}' requires at least two options."),
					FText::FromName(Node.NodeId)));
			}
			TSet<FName> ChoiceIds;
			for (const FNKMDialogueChoice& Choice : Node.Choices)
			{
				if (Choice.ChoiceId.IsNone() || Choice.TextId.IsNone() || Choice.TargetNodeId.IsNone()
					|| ChoiceIds.Contains(Choice.ChoiceId) || TextIds.Contains(Choice.TextId))
				{
					return SetValidationError(OutError, FText::Format(
						LOCTEXT("InvalidChoiceOption", "Choice node '{0}' has an invalid or duplicate option identity."),
						FText::FromName(Node.NodeId)));
				}
				ChoiceIds.Add(Choice.ChoiceId);
				TextIds.Add(Choice.TextId);
				if (bValidateLocalization && !Choice.LabelText.IsSet())
				{
					return SetValidationError(OutError, FText::Format(
						LOCTEXT("MissingChoiceTextReference", "Choice option '{0}' has no localization reference."),
						FText::FromName(Choice.ChoiceId)));
				}
				if (!ValidateFormatBindings(Choice.FormatBindings, Choice.TextId, OutError))
				{
					return false;
				}
			}
		}
		else if ((Node.Type == ENKMDialogueNodeType::Entry
			|| Node.Type == ENKMDialogueNodeType::Action
			|| Node.Type == ENKMDialogueNodeType::SubDialogue)
			&& Node.NextNodeId.IsNone())
		{
			return SetValidationError(OutError, FText::Format(
				LOCTEXT("InvalidSequentialNode", "Sequential node '{0}' requires a next target."), FText::FromName(Node.NodeId)));
		}
		else if (Node.Type == ENKMDialogueNodeType::Action && Node.ActionId.IsNone())
		{
			return SetValidationError(OutError, FText::Format(
				LOCTEXT("InvalidAction", "Action node '{0}' requires an ActionId."), FText::FromName(Node.NodeId)));
		}
		else if (Node.Type == ENKMDialogueNodeType::SubDialogue && !Node.SubDialogueAsset.IsValid())
		{
			return SetValidationError(OutError, FText::Format(
				LOCTEXT("InvalidSubDialogue", "SubDialogue node '{0}' requires a valid asset path."), FText::FromName(Node.NodeId)));
		}
		else if (Node.Type == ENKMDialogueNodeType::Branch)
		{
			if (Node.BranchCases.IsEmpty() || Node.DefaultNodeId.IsNone())
			{
				return SetValidationError(OutError, FText::Format(
					LOCTEXT("InvalidBranch", "Branch node '{0}' requires cases and a default target."),
					FText::FromName(Node.NodeId)));
			}
			TSet<FName> CaseIds;
			for (const FNKMDialogueBranchCase& BranchCase : Node.BranchCases)
			{
				if (BranchCase.CaseId.IsNone() || BranchCase.TargetNodeId.IsNone() || CaseIds.Contains(BranchCase.CaseId))
				{
					return SetValidationError(OutError, FText::Format(
						LOCTEXT("InvalidBranchCase", "Branch node '{0}' has an invalid or duplicate case."),
						FText::FromName(Node.NodeId)));
				}
				CaseIds.Add(BranchCase.CaseId);
			}
		}
		else if (Node.Type == ENKMDialogueNodeType::Jump && Node.JumpTargetNodeId.IsNone())
		{
			return SetValidationError(OutError, FText::Format(
				LOCTEXT("InvalidJump", "Jump node '{0}' requires a target."), FText::FromName(Node.NodeId)));
		}
	}

	const FNKMDialogueNodeData* const* EntryNode = NodesById.Find(EntryNodeId);
	if (!EntryNode || (*EntryNode)->Type != ENKMDialogueNodeType::Entry)
	{
		return SetValidationError(OutError,
			LOCTEXT("InvalidEntryReference", "EntryNodeId must reference an Entry node."));
	}

	auto ValidateTarget = [&NodesById, &OutError](const FName OwnerId, const FName TargetId)
	{
		if (!TargetId.IsNone() && !NodesById.Contains(TargetId))
		{
			OutError = FText::Format(
				LOCTEXT("MissingTarget", "Node '{0}' references missing target '{1}'."),
				FText::FromName(OwnerId), FText::FromName(TargetId));
			return false;
		}
		return true;
	};

	for (const FNKMDialogueNodeData& Node : Nodes)
	{
		if ((Node.Type == ENKMDialogueNodeType::Entry
			|| Node.Type == ENKMDialogueNodeType::Line
			|| Node.Type == ENKMDialogueNodeType::Action
			|| Node.Type == ENKMDialogueNodeType::SubDialogue)
			&& !ValidateTarget(Node.NodeId, Node.NextNodeId))
		{
			return false;
		}
		if (Node.Type == ENKMDialogueNodeType::Jump
			&& !ValidateTarget(Node.NodeId, Node.JumpTargetNodeId))
		{
			return false;
		}
		if (Node.Type == ENKMDialogueNodeType::Branch)
		{
			if (!ValidateTarget(Node.NodeId, Node.DefaultNodeId))
			{
				return false;
			}
			for (const FNKMDialogueBranchCase& BranchCase : Node.BranchCases)
			{
				if (!ValidateTarget(Node.NodeId, BranchCase.TargetNodeId))
				{
					return false;
				}
			}
		}
		if (Node.Type == ENKMDialogueNodeType::Choice)
		{
			for (const FNKMDialogueChoice& Choice : Node.Choices)
			{
				if (!ValidateTarget(Node.NodeId, Choice.TargetNodeId))
				{
					return false;
				}
			}
		}
	}

	// Validate graph semantics after all structural targets are known.
	auto GatherTargets = [](const FNKMDialogueNodeData& Node, TArray<FName>& OutTargets)
	{
		OutTargets.Reset();
		switch (Node.Type)
		{
		case ENKMDialogueNodeType::Entry:
		case ENKMDialogueNodeType::Line:
		case ENKMDialogueNodeType::Action:
		case ENKMDialogueNodeType::SubDialogue:
			OutTargets.Add(Node.NextNodeId);
			break;
		case ENKMDialogueNodeType::Jump:
			OutTargets.Add(Node.JumpTargetNodeId);
			break;
		case ENKMDialogueNodeType::Branch:
			OutTargets.Add(Node.DefaultNodeId);
			for (const FNKMDialogueBranchCase& BranchCase : Node.BranchCases)
			{
				OutTargets.Add(BranchCase.TargetNodeId);
			}
			break;
		case ENKMDialogueNodeType::Choice:
			for (const FNKMDialogueChoice& Choice : Node.Choices)
			{
				OutTargets.Add(Choice.TargetNodeId);
			}
			break;
		case ENKMDialogueNodeType::Return:
		case ENKMDialogueNodeType::End:
			break;
		}
	};

	TSet<FName> Reachable;
	TArray<FName> PendingNodes{EntryNodeId};
	TArray<FName> Targets;
	while (!PendingNodes.IsEmpty())
	{
		const FName NodeId = PendingNodes.Pop(EAllowShrinking::No);
		if (Reachable.Contains(NodeId))
		{
			continue;
		}
		Reachable.Add(NodeId);
		GatherTargets(*NodesById.FindChecked(NodeId), Targets);
		for (const FName Target : Targets)
		{
			if (!Target.IsNone() && !Reachable.Contains(Target))
			{
				PendingNodes.Add(Target);
			}
		}
	}
	if (Reachable.Num() != Nodes.Num())
	{
		for (const FNKMDialogueNodeData& Node : Nodes)
		{
			if (!Reachable.Contains(Node.NodeId))
			{
				return SetValidationError(OutError, FText::Format(
					LOCTEXT("UnreachableNode", "Node '{0}' cannot be reached from Entry."),
					FText::FromName(Node.NodeId)));
			}
		}
	}

	TSet<FName> CanTerminate;
	for (const FNKMDialogueNodeData& Node : Nodes)
	{
		if (Node.Type == ENKMDialogueNodeType::End || Node.Type == ENKMDialogueNodeType::Return)
		{
			CanTerminate.Add(Node.NodeId);
		}
	}
	bool bChanged = true;
	while (bChanged)
	{
		bChanged = false;
		for (const FNKMDialogueNodeData& Node : Nodes)
		{
			if (CanTerminate.Contains(Node.NodeId))
			{
				continue;
			}
			GatherTargets(Node, Targets);
			if (Targets.ContainsByPredicate([&CanTerminate](const FName Target) { return CanTerminate.Contains(Target); }))
			{
				CanTerminate.Add(Node.NodeId);
				bChanged = true;
			}
		}
	}
	for (const FName NodeId : Reachable)
	{
		if (!CanTerminate.Contains(NodeId))
		{
			return SetValidationError(OutError, FText::Format(
				LOCTEXT("NonTerminatingNode", "Node '{0}' has no path to End or Return."),
				FText::FromName(NodeId)));
		}
	}

	if (bRequireSpeakerAssets)
	{
		TMap<FName, const UNKMDialogueSpeakerDataAsset*> SpeakersById;
		for (const UNKMDialogueSpeakerDataAsset* Speaker : SpeakerAssets)
		{
			if (!Speaker || Speaker->SpeakerId.IsNone() || SpeakersById.Contains(Speaker->SpeakerId))
			{
				return SetValidationError(OutError,
					LOCTEXT("InvalidSpeakerAssets", "Dialogue contains a null, unnamed, or duplicate speaker asset."));
			}
			SpeakersById.Add(Speaker->SpeakerId, Speaker);
		}
		for (const FNKMDialogueNodeData& Node : Nodes)
		{
			if (Node.Type == ENKMDialogueNodeType::Line && !SpeakersById.Contains(Node.SpeakerId))
			{
				return SetValidationError(OutError, FText::Format(
					LOCTEXT("MissingSpeaker", "Line node '{0}' references missing speaker '{1}'."),
					FText::FromName(Node.NodeId), FText::FromName(Node.SpeakerId)));
			}
		}
	}

	return true;
}

#undef LOCTEXT_NAMESPACE
