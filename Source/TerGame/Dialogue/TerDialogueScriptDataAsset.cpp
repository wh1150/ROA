#include "Dialogue/TerDialogueScriptDataAsset.h"
#include "Dialogue/TerDialogueActionPayload.h"
#include "Dialogue/TerDialogueSettings.h"
#include "Internationalization/LocKeyFuncs.h"

#include "Dialogue/TerDialogueSpeakerDataAsset.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerDialogueScriptDataAsset)

#define LOCTEXT_NAMESPACE "TerDialogueScriptDataAsset"

namespace
{
	bool SetValidationError(FText& OutError, const FText& Error)
	{
		OutError = Error;
		return false;
	}

	bool ValidateFormatBindings(
		const TArray<FTerDialogueFormatBinding>& Bindings,
		const FName OwnerId,
		FText& OutError)
	{
		TSet<FString, FLocKeySetFuncs> ArgumentNames;
		for (const FTerDialogueFormatBinding& Binding : Bindings)
		{
			if (Binding.ArgumentName.IsEmpty() || Binding.ProviderId.IsNone() || Binding.ValueKey.IsNone())
			{
				return SetValidationError(OutError, FText::Format(
					LOCTEXT("InvalidFormatBinding", "Text '{0}' has an incomplete format argument binding."),
					FText::FromName(OwnerId)));
			}
			if (ArgumentNames.Contains(Binding.ArgumentName))
			{
				return SetValidationError(OutError, FText::Format(
					LOCTEXT("DuplicateFormatBinding", "Text '{0}' has duplicate format argument '{1}'."),
					FText::FromName(OwnerId), FText::FromString(Binding.ArgumentName)));
			}
			ArgumentNames.Add(Binding.ArgumentName);
		}
		return true;
	}
}

bool UTerDialogueScriptDataAsset::ValidateDialogue(
	FText& OutError,
	const bool bValidateLocalization,
	const bool bRequireSpeakerAssets,
	const bool bInitiallyVisible) const
{
	OutError = FText::GetEmpty();
	if (ExecutionMode != ETerDialogueExecutionMode::Dialogue && ExecutionMode != ETerDialogueExecutionMode::CinematicOnly)
	{ return SetValidationError(OutError, LOCTEXT("UnknownExecutionMode", "Unknown Dialogue execution mode.")); }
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

	TMap<FName, const FTerDialogueNodeData*> NodesById;
	TSet<FName> TextIds;
	for (const FTerDialogueNodeData& Node : Nodes)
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
		if (Node.bContinueImmediately
			&& (SchemaVersion < 11 || Node.Type != ETerDialogueNodeType::Line
				|| Node.AdvancePolicy != ETerDialogueAdvancePolicy::Timed
				|| ExecutionMode != ETerDialogueExecutionMode::CinematicOnly))
		{
			return SetValidationError(OutError, LOCTEXT("ImmediateLinePolicy",
				"Continue Immediately requires a CinematicOnly Timed Line and schema version 11."));
		}
		if ((Node.Type == ETerDialogueNodeType::Fork || Node.Type == ETerDialogueNodeType::Parallel || Node.Type == ETerDialogueNodeType::Join || Node.Type == ETerDialogueNodeType::Merge) && SchemaVersion < 9)
		{ return SetValidationError(OutError, LOCTEXT("ParallelSchema", "Fork/Parallel/Join/Merge require schema version 9.")); }
		if (Node.Type == ETerDialogueNodeType::SetUIVisibility && SchemaVersion < 8)
		{ return SetValidationError(OutError, LOCTEXT("VisibilitySchema", "SetUIVisibility requires schema version 8.")); }
		if (ExecutionMode == ETerDialogueExecutionMode::CinematicOnly && Node.Type == ETerDialogueNodeType::SetUIVisibility && Node.bUIVisible)
		{ return SetValidationError(OutError, LOCTEXT("CinematicShowUI", "CinematicOnly cannot show Dialogue UI.")); }
		if ((Node.Type == ETerDialogueNodeType::Delay || ExecutionMode != ETerDialogueExecutionMode::Dialogue) && SchemaVersion < 7)
		{ return SetValidationError(OutError, LOCTEXT("ModeSchema", "Delay and CinematicOnly require schema version 7.")); }
		if (ExecutionMode == ETerDialogueExecutionMode::CinematicOnly
			&& (Node.Type == ETerDialogueNodeType::Choice || (Node.Type == ETerDialogueNodeType::Line && Node.AdvancePolicy == ETerDialogueAdvancePolicy::Manual)))
		{ return SetValidationError(OutError, LOCTEXT("CinematicInput", "CinematicOnly cannot contain a manual Line or Choice. Use timed Lines or control-flow nodes.")); }
		if (Node.Type == ETerDialogueNodeType::Delay && (!FMath::IsFinite(Node.DelaySeconds) || Node.DelaySeconds < 0.f))
		{ return SetValidationError(OutError, LOCTEXT("DelayDuration", "Delay requires finite non-negative seconds.")); }

		if (Node.Type == ETerDialogueNodeType::Line)
		{
			if (!FMath::IsFinite(Node.MinimumDisplaySeconds) || Node.MinimumDisplaySeconds < 0.0f
				|| (Node.AdvancePolicy == ETerDialogueAdvancePolicy::Timed && Node.MinimumDisplaySeconds <= 0.0f))
			{
				return SetValidationError(OutError, LOCTEXT("InvalidLineDuration", "Timed lines require a finite positive display duration."));
			}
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
		else if (Node.Type == ETerDialogueNodeType::Choice)
		{
			if (Node.Choices.Num() < 2)
			{
				return SetValidationError(OutError, FText::Format(
					LOCTEXT("InvalidChoice", "Choice node '{0}' requires at least two options."),
					FText::FromName(Node.NodeId)));
			}
			TSet<FName> ChoiceIds;
			for (const FTerDialogueChoice& Choice : Node.Choices)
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
		else if ((Node.Type == ETerDialogueNodeType::Entry
			|| Node.Type == ETerDialogueNodeType::Delay
			|| Node.Type == ETerDialogueNodeType::SetUIVisibility
			|| Node.Type == ETerDialogueNodeType::Join
			|| Node.Type == ETerDialogueNodeType::Merge
			|| Node.Type == ETerDialogueNodeType::Action
			|| Node.Type == ETerDialogueNodeType::SubDialogue)
			&& Node.NextNodeId.IsNone())
		{
			return SetValidationError(OutError, FText::Format(
				LOCTEXT("InvalidSequentialNode", "Sequential node '{0}' requires a next target."), FText::FromName(Node.NodeId)));
		}
		else if (Node.Type == ETerDialogueNodeType::Action && Node.ActionId.IsNone() && !Node.ActionTag.IsValid())
		{
			return SetValidationError(OutError, FText::Format(
				LOCTEXT("InvalidAction", "Action node '{0}' requires an ActionId."), FText::FromName(Node.NodeId)));
		}
		else if (Node.Type == ETerDialogueNodeType::Action
			&& (!Node.ActionTag.IsValid() || Node.ActionWaitPolicy == ETerDialogueActionWaitPolicy::WaitForCompletion)
			&& (!FMath::IsFinite(Node.ActionTimeoutSeconds) || Node.ActionTimeoutSeconds <= 0.0f))
		{
			return SetValidationError(OutError, LOCTEXT("InvalidActionTimeout", "Waiting message actions require a finite positive timeout."));
		}
		else if (Node.Type == ETerDialogueNodeType::Action && (Node.ActionPayload.IsValid() || Node.ActionPayloadVersion != 0)
			&& (SchemaVersion < 6 || !TerDialogueActionPayload::Validate(Node.ActionTag, Node.ActionPayloadVersion, Node.ActionPayload, OutError)))
		{
			if (OutError.IsEmpty()) { OutError = LOCTEXT("TypedPayloadSchema", "Typed Action payload requires Dialogue schema version 6."); }
			return false;
		}
		else if (Node.Type == ETerDialogueNodeType::SubDialogue && !Node.SubDialogueAsset.IsValid())
		{
			return SetValidationError(OutError, FText::Format(
				LOCTEXT("InvalidSubDialogue", "SubDialogue node '{0}' requires a valid asset path."), FText::FromName(Node.NodeId)));
		}
		else if (Node.Type == ETerDialogueNodeType::Branch)
		{
			if (Node.BranchCases.IsEmpty() || Node.DefaultNodeId.IsNone())
			{
				return SetValidationError(OutError, FText::Format(
					LOCTEXT("InvalidBranch", "Branch node '{0}' requires cases and a default target."),
					FText::FromName(Node.NodeId)));
			}
			TSet<FName> CaseIds;
			for (const FTerDialogueBranchCase& BranchCase : Node.BranchCases)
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
		else if (Node.Type == ETerDialogueNodeType::Jump && Node.JumpTargetNodeId.IsNone())
		{
			return SetValidationError(OutError, FText::Format(
				LOCTEXT("InvalidJump", "Jump node '{0}' requires a target."), FText::FromName(Node.NodeId)));
		}
	}

	const FTerDialogueNodeData* const* EntryNode = NodesById.Find(EntryNodeId);
	if (!EntryNode || (*EntryNode)->Type != ETerDialogueNodeType::Entry)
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

	for (const FTerDialogueNodeData& Node : Nodes)
	{
		if ((Node.Type == ETerDialogueNodeType::Entry
			|| Node.Type == ETerDialogueNodeType::Delay
			|| Node.Type == ETerDialogueNodeType::SetUIVisibility
			|| Node.Type == ETerDialogueNodeType::Join
			|| Node.Type == ETerDialogueNodeType::Merge
			|| Node.Type == ETerDialogueNodeType::Line
			|| Node.Type == ETerDialogueNodeType::Action
			|| Node.Type == ETerDialogueNodeType::SubDialogue)
			&& !ValidateTarget(Node.NodeId, Node.NextNodeId))
		{
			return false;
		}
		if (Node.Type == ETerDialogueNodeType::Jump
			&& !ValidateTarget(Node.NodeId, Node.JumpTargetNodeId))
		{
			return false;
		}
		if (Node.Type == ETerDialogueNodeType::Branch)
		{
			if (!ValidateTarget(Node.NodeId, Node.DefaultNodeId))
			{
				return false;
			}
			for (const FTerDialogueBranchCase& BranchCase : Node.BranchCases)
			{
				if (!ValidateTarget(Node.NodeId, BranchCase.TargetNodeId))
				{
					return false;
				}
			}
		}
		if (Node.Type == ETerDialogueNodeType::Choice)
		{
			for (const FTerDialogueChoice& Choice : Node.Choices)
			{
				if (!ValidateTarget(Node.NodeId, Choice.TargetNodeId))
				{
					return false;
				}
			}
		}
	}

	TMap<FName, FGameplayTag> ResultTags;
	for (const auto& Node : Nodes)
	{
		if (Node.Type == ETerDialogueNodeType::SubDialogue)
		{
			TSet<FName> ExportTargets;
			for (const auto& Pair : Node.SubDialogueResultExports)
			{
				if (SchemaVersion < 10 || Pair.Key.IsNone() || Pair.Value.IsNone() || ExportTargets.Contains(Pair.Value))
				{ OutError = FText::FromString(TEXT("Result exports require schema 10, non-empty keys and unique output keys.")); return false; }
				ExportTargets.Add(Pair.Value);
			}
		}
		if (Node.Type == ETerDialogueNodeType::Action)
		{
			if (!Node.ExecutionFailureTarget.IsNone() && (SchemaVersion < 10 || !Node.ActionTag.IsValid() || Node.ActionWaitPolicy != ETerDialogueActionWaitPolicy::WaitForCompletion))
			{ OutError = FText::FromString(TEXT("ExecutionFailureTarget requires schema 10 and a waiting message Action.")); return false; }
			if (!ValidateTarget(Node.NodeId, Node.ExecutionFailureTarget)) { return false; }
			if (!Node.ResultKey.IsNone())
			{
				if (SchemaVersion < 10 || !Node.ActionTag.IsValid() || Node.ActionWaitPolicy != ETerDialogueActionWaitPolicy::WaitForCompletion
					|| !GetDefault<UTerDialogueSettings>()->FindActionSchema(Node.ActionTag))
				{ OutError = FText::FromString(TEXT("ResultKey requires schema 10 and a registered waiting Action.")); return false; }
				if (ResultTags.Contains(Node.ResultKey) && ResultTags[Node.ResultKey] != Node.ActionTag)
				{ OutError = FText::FromString(TEXT("ResultKey has ambiguous Action schemas.")); return false; }
				ResultTags.Add(Node.ResultKey, Node.ActionTag);
			}
		}
	}
	for (const auto& Node : Nodes)
	{
		if (Node.Type != ETerDialogueNodeType::Branch) { continue; }
		for (const auto& Case : Node.BranchCases)
		{
			if (Case.Condition.Source != ETerDialogueConditionSource::ActionResult) { continue; }
			const auto& P = Case.Condition.Result;
			FGameplayTag Tag = ResultTags.FindRef(P.ResultKey);
			FName LocalKey = P.ResultKey;
			// Nested Join results carry one lane prefix per group. Prefer exact local keys,
			// then remove only known lane IDs (longest first), never arbitrary segments.
			for (int32 Depth = 0; !Tag.IsValid() && Depth < 16; ++Depth)
			{
				FString Prefix;
				for (const auto& Producer : Nodes) { for (const FName Lane : Producer.ParallelTargets)
				{ const FString Candidate = Lane.ToString() + TEXT("."); if (Candidate.Len() > Prefix.Len() && LocalKey.ToString().StartsWith(Candidate)) { Prefix = Candidate; } } }
				if (Prefix.IsEmpty()) { break; }
				LocalKey = FName(*LocalKey.ToString().RightChop(Prefix.Len())); Tag = ResultTags.FindRef(LocalKey);
			}
			bool bExported = false;
			for (const auto& Producer : Nodes)
			{
				if (Producer.Type == ETerDialogueNodeType::SubDialogue && Producer.SubDialogueResultExports.FindKey(LocalKey)) { bExported = true; }
			}
			if (!Tag.IsValid() && bExported) { Tag = P.ActionTag; }
			if (SchemaVersion < 10 || !Tag.IsValid() || (P.ActionTag.IsValid() && P.ActionTag != Tag) || !TerDialogueActionResults::ValidatePredicate(Tag, P, OutError))
			{ if (OutError.IsEmpty()) { OutError = FText::FromString(TEXT("Unknown/ambiguous ActionResult producer. Exported results require ActionTag.")); } return false; }
		}
	}
	// Validate graph semantics after all structural targets are known.
	auto GatherTargets = [](const FTerDialogueNodeData& Node, TArray<FName>& OutTargets)
	{
		OutTargets.Reset();
		switch (Node.Type)
		{
		case ETerDialogueNodeType::Entry:
		case ETerDialogueNodeType::Delay:
		case ETerDialogueNodeType::SetUIVisibility:
		case ETerDialogueNodeType::Join:
		case ETerDialogueNodeType::Merge:
		case ETerDialogueNodeType::Line:
		case ETerDialogueNodeType::Action:
		case ETerDialogueNodeType::SubDialogue:
			OutTargets.Add(Node.NextNodeId);
			if (Node.Type == ETerDialogueNodeType::Action && !Node.ExecutionFailureTarget.IsNone()) { OutTargets.Add(Node.ExecutionFailureTarget); }
			break;
		case ETerDialogueNodeType::Fork:
		case ETerDialogueNodeType::Parallel:
			OutTargets.Append(Node.ParallelTargets);
			break;
		case ETerDialogueNodeType::Jump:
			OutTargets.Add(Node.JumpTargetNodeId);
			break;
		case ETerDialogueNodeType::Branch:
			OutTargets.Add(Node.DefaultNodeId);
			for (const FTerDialogueBranchCase& BranchCase : Node.BranchCases)
			{
				OutTargets.Add(BranchCase.TargetNodeId);
			}
			break;
		case ETerDialogueNodeType::Choice:
			for (const FTerDialogueChoice& Choice : Node.Choices)
			{
				OutTargets.Add(Choice.TargetNodeId);
			}
			break;
		case ETerDialogueNodeType::Return:
		case ETerDialogueNodeType::End:
			break;
		}
	};

	// Structured ownership prevents cross-lane input, early End and unscoped joins.
	TMap<FName, FName> JoinOwners;
	for (const auto& Node : Nodes)
	{
		if (Node.Type != ETerDialogueNodeType::Fork && Node.Type != ETerDialogueNodeType::Parallel) { continue; }
		const auto* Boundary = NodesById.Find(Node.JoinNodeId);
		if (Node.ParallelTargets.Num() < 2 || Node.ParallelTargets.Num() > 16 || !Boundary
			|| ((*Boundary)->Type != ETerDialogueNodeType::Join && (*Boundary)->Type != ETerDialogueNodeType::Merge)
			|| JoinOwners.Contains(Node.JoinNodeId))
		{ return SetValidationError(OutError, LOCTEXT("InvalidParallelGroup", "Fork/Parallel requires 2-16 distinct lanes and an exclusive Join/Merge boundary.")); }
		TSet<FName> Starts;
		for (FName Target : Node.ParallelTargets)
		{
			if (Target.IsNone() || Target == Node.JoinNodeId || Starts.Contains(Target) || !ValidateTarget(Node.NodeId, Target))
			{ return SetValidationError(OutError, LOCTEXT("InvalidParallelTarget", "Parallel lane entries must be distinct existing nodes, not the boundary.")); }
			Starts.Add(Target);
		}
		JoinOwners.Add(Node.JoinNodeId, Node.NodeId);
	}
	TMap<FName, TPair<FName, int32>> Regions;
	for (const auto& Fork : Nodes)
	{
		if (Fork.Type != ETerDialogueNodeType::Fork && Fork.Type != ETerDialogueNodeType::Parallel) { continue; }
		for (int32 Lane = 0; Lane < Fork.ParallelTargets.Num(); ++Lane)
		{
			TSet<FName> Visiting, Visited;
			// Iterative DFS keeps validation safe even for long externally authored lanes.
			TArray<TPair<FName, bool>> Pending;
			Pending.Emplace(Fork.ParallelTargets[Lane], false);
			while (!Pending.IsEmpty())
			{
				const auto Item = Pending.Pop(EAllowShrinking::No);
				const FName Id = Item.Key;
				if (Item.Value) { Visiting.Remove(Id); Visited.Add(Id); continue; }
				if (Id == Fork.JoinNodeId) { continue; }
				if (Visiting.Contains(Id)) { OutError = LOCTEXT("ParallelCycle", "Parallel lanes cannot contain cycles or recursive Forks."); return false; }
				if (Visited.Contains(Id)) { continue; }
				const auto Region = TPair<FName, int32>(Fork.NodeId, Lane);
				if (const auto* Existing = Regions.Find(Id); Existing && *Existing != Region)
				{ OutError = LOCTEXT("CrossedParallelLane", "Parallel lanes cannot share flow nodes before their Join/Merge."); return false; }
				Regions.Add(Id, Region);
				const auto& Current = *NodesById.FindChecked(Id);
				if (Current.Type == ETerDialogueNodeType::Line || Current.Type == ETerDialogueNodeType::Choice || Current.Type == ETerDialogueNodeType::SetUIVisibility
					|| Current.Type == ETerDialogueNodeType::Entry || Current.Type == ETerDialogueNodeType::End || Current.Type == ETerDialogueNodeType::Return
					|| Current.Type == ETerDialogueNodeType::Join || Current.Type == ETerDialogueNodeType::Merge)
				{ OutError = FText::Format(LOCTEXT("InvalidParallelLaneNode", "Parallel node '{0}' requires control flow to its configured boundary, without presentation or early End/Return."), FText::FromName(Id)); return false; }
				Visiting.Add(Id);
				TArray<FName> Next;
				if (Current.Type == ETerDialogueNodeType::Fork || Current.Type == ETerDialogueNodeType::Parallel)
				{
					// A nested group returns at its own boundary's next, not through its child lanes.
					if (Current.JoinNodeId == Fork.JoinNodeId) { OutError = LOCTEXT("SharedBoundary", "Nested groups require their own boundary."); return false; }
					const auto& Boundary = *NodesById.FindChecked(Current.JoinNodeId);
					if (const auto* Existing = Regions.Find(Boundary.NodeId); Existing && *Existing != Region)
					{ OutError = LOCTEXT("CrossedBoundary", "Nested boundaries cannot be shared across parallel lanes."); return false; }
					Regions.Add(Boundary.NodeId, Region);
					Next.Add(Boundary.NextNodeId);
				}
				else { GatherTargets(Current, Next); }
				Pending.Emplace(Id, true);
				for (int32 Index = Next.Num() - 1; Index >= 0; --Index) { Pending.Emplace(Next[Index], false); }
			}
		}
	}
	auto RegionOf = [&Regions](FName Id) { const auto* Region = Regions.Find(Id); return Region ? *Region : TPair<FName, int32>(NAME_None, INDEX_NONE); };
	for (const auto& Node : Nodes)
	{
		if ((Node.Type == ETerDialogueNodeType::Join || Node.Type == ETerDialogueNodeType::Merge) && !JoinOwners.Contains(Node.NodeId))
		{ return SetValidationError(OutError, LOCTEXT("OrphanJoin", "Join/Merge requires exactly one owning Fork/Parallel.")); }
		if (Node.Type == ETerDialogueNodeType::Fork || Node.Type == ETerDialogueNodeType::Parallel) { continue; }
		TArray<FName> Next; GatherTargets(Node, Next);
		const auto Region = RegionOf(Node.NodeId);
		for (FName Target : Next)
		{
			if (const FName* Owner = JoinOwners.Find(Target))
			{
				if (Region.Key == *Owner) { continue; }
			}
			else if (RegionOf(Target) == Region) { continue; }
			return SetValidationError(OutError, LOCTEXT("CrossScopeEdge", "Flow cannot enter or leave a parallel lane except through its Fork and configured Join/Merge."));
		}
	}

	// Track both visibility states at merges; a visible route must not mask a hidden input route.
	TSet<FName> VisitedVisible, VisitedHidden;
	TArray<TPair<FName, bool>> PendingVisibility;
	PendingVisibility.Emplace(EntryNodeId, bInitiallyVisible && ExecutionMode != ETerDialogueExecutionMode::CinematicOnly);
	TArray<FName> VisibilityTargets;
	while (!PendingVisibility.IsEmpty())
	{
		const auto Item = PendingVisibility.Pop(EAllowShrinking::No);
		auto& Visited = Item.Value ? VisitedVisible : VisitedHidden;
		if (Visited.Contains(Item.Key)) { continue; }
		Visited.Add(Item.Key);
		const auto& Node = *NodesById.FindChecked(Item.Key);
		if (!Item.Value && (Node.Type == ETerDialogueNodeType::Choice
			|| (Node.Type == ETerDialogueNodeType::Line && Node.AdvancePolicy == ETerDialogueAdvancePolicy::Manual)))
		{ return SetValidationError(OutError, FText::Format(LOCTEXT("HiddenInput", "Node '{0}' waits for input while Dialogue UI is hidden. Show UI first or use a timed Line."), FText::FromName(Node.NodeId))); }
		const bool bNextVisible = Node.Type == ETerDialogueNodeType::SetUIVisibility ? Node.bUIVisible : Item.Value;
		GatherTargets(Node, VisibilityTargets);
		for (FName Target : VisibilityTargets) { if (!Target.IsNone()) { PendingVisibility.Emplace(Target, bNextVisible); } }
	}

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
		for (const FTerDialogueNodeData& Node : Nodes)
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
	for (const FTerDialogueNodeData& Node : Nodes)
	{
		if (Node.Type == ETerDialogueNodeType::End || Node.Type == ETerDialogueNodeType::Return)
		{
			CanTerminate.Add(Node.NodeId);
		}
	}
	bool bChanged = true;
	while (bChanged)
	{
		bChanged = false;
		for (const FTerDialogueNodeData& Node : Nodes)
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
		TMap<FName, const UTerDialogueSpeakerDataAsset*> SpeakersById;
		for (const UTerDialogueSpeakerDataAsset* Speaker : SpeakerAssets)
		{
			if (!Speaker || Speaker->SpeakerId.IsNone() || SpeakersById.Contains(Speaker->SpeakerId))
			{
				return SetValidationError(OutError,
					LOCTEXT("InvalidSpeakerAssets", "Dialogue contains a null, unnamed, or duplicate speaker asset."));
			}
			SpeakersById.Add(Speaker->SpeakerId, Speaker);
		}
		for (const FTerDialogueNodeData& Node : Nodes)
		{
			if (Node.Type == ETerDialogueNodeType::Line && !SpeakersById.Contains(Node.SpeakerId))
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
