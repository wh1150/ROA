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
}

bool UNKMDialogueScriptDataAsset::ValidateDialogue(
	FText& OutError,
	const bool bValidateLocalization,
	const bool bRequireSpeakerAssets) const
{
	OutError = FText::GetEmpty();
	if (SchemaVersion != SupportedSchemaVersion)
	{
		return SetValidationError(OutError, FText::Format(
			LOCTEXT("UnsupportedSchema", "Dialogue schema version {0} is unsupported; expected {1}."),
			FText::AsNumber(SchemaVersion), FText::AsNumber(SupportedSchemaVersion)));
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
			}
		}
		else if (Node.Type == ENKMDialogueNodeType::Entry && Node.NextNodeId.IsNone())
		{
			return SetValidationError(OutError, FText::Format(
				LOCTEXT("InvalidEntry", "Entry node '{0}' requires a next target."), FText::FromName(Node.NodeId)));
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
		if ((Node.Type == ENKMDialogueNodeType::Entry || Node.Type == ENKMDialogueNodeType::Line)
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
