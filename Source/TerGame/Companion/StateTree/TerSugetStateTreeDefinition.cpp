// Copyright Epic Games, Inc. All Rights Reserved.
#include "Companion/StateTree/TerSugetStateTreeComponent.h"
#if WITH_EDITOR
#include "Companion/StateTree/TerSugetStateTreeNodes.h"
#include "Companion/TerCompanionTags.h"
#include "Components/StateTreeComponentSchema.h"
#include "StateTree.h"
#include "StateTreeEditorData.h"
#include "StateTreeState.h"
#include "StateTreeEditingSubsystem.h"
#include "StateTreeCompilerLog.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Misc/PackageName.h"
#endif

UStateTree* UTerSugetStateTreeComponent::CreateDefaultDefinition()
{
#if WITH_EDITOR
	const TCHAR* PackageName = TEXT("/Game/Ter/Companion/StateTree/ST_Suget");
	UPackage* Package = CreatePackage(PackageName);
	// Fully load an existing package before rebuilding; saving must not merge stale disk exports.
	UStateTree* Tree = FPackageName::DoesPackageExist(PackageName)
		? LoadObject<UStateTree>(nullptr, TEXT("/Game/Ter/Companion/StateTree/ST_Suget.ST_Suget"))
		: nullptr;
	const bool bNewAsset = Tree == nullptr;
	if (!Tree) Tree = NewObject<UStateTree>(Package, TEXT("ST_Suget"), RF_Public | RF_Standalone | RF_Transactional);
	Tree->Modify();
	auto* Data = NewObject<UStateTreeEditorData>(Tree, NAME_None, RF_Transactional);
	Tree->EditorData = Data;
	Data->Schema = NewObject<UStateTreeComponentSchema>(Data);
	auto& Root = Data->AddSubTree(TEXT("Suget"));
	Root.SelectionBehavior = EStateTreeStateSelectionBehavior::TrySelectChildrenWithHighestUtility;
	Root.AddTask<FTerSugetActionTask>().GetInstanceData().Action = ETerSugetTreeAction::Timers;
	Root.AddTask<FTerSugetActionTask>().GetInstanceData().Action = ETerSugetTreeAction::Prepare;
	auto& Reselect = Root.AddTransition(EStateTreeTransitionTrigger::OnTick, EStateTreeTransitionType::GotoState, &Root);
	Reselect.Priority = EStateTreeTransitionPriority::Critical;
	Reselect.AddConditionWithOuter<FTerSugetBehaviorCondition>(&Root).GetInstanceData().Test = ETerSugetTreeTest::ReselectBehavior;

	const auto AddBehavior = [&](FName Name, FGameplayTag Tag, ETerSugetTreeAction Action) -> UStateTreeState&
	{
		auto& State = Root.AddChildState(Name);
		if (Tag.IsValid())
		{
			State.AddEnterCondition<FTerSugetBehaviorCondition>().GetInstanceData().Behavior = Tag;
			State.AddConsideration<FTerSugetBehaviorPriority>().GetInstanceData().Behavior = Tag;
		}
		else State.Weight = 0.0f;
		auto& TaskNode = State.AddTask<FTerSugetActivateBehaviorTask>();
		auto& Task = TaskNode.GetInstanceData();
		Task.Behavior = Tag;
		Task.bActivateBehavior = true;
		Task.Action = Action;
		State.AddTransition(EStateTreeTransitionTrigger::OnStateCompleted, EStateTreeTransitionType::GotoState, &Root);
		return State;
	};
	const auto AddPhase = [](UStateTreeState& Parent, FName Name, ETerSugetTreeAction Action) -> UStateTreeState&
	{
		auto& Phase = Parent.AddChildState(Name);
		Phase.AddTask<FTerSugetActionTask>().GetInstanceData().Action = Action;
		return Phase;
	};
	const auto Gate = [](UStateTreeState& State, ETerSugetTreeTest Test, bool bExpected)
	{
		auto& Condition = State.AddEnterCondition<FTerSugetBehaviorCondition>().GetInstanceData();
		Condition.Test = Test;
		Condition.bExpected = bExpected;
	};
	auto& Frightened = AddBehavior(TEXT("Frightened"), TerCompanionTags::Behavior_Frightened, ETerSugetTreeAction::None);
	auto& Reaction = AddPhase(Frightened, TEXT("EncounterReaction"), ETerSugetTreeAction::EncounterReaction);
	Gate(Reaction, ETerSugetTreeTest::EncounterReactionActive, true);
	auto& MoveToCover = AddPhase(Frightened, TEXT("MoveToCover"), ETerSugetTreeAction::MoveToCover);
	Gate(MoveToCover, ETerSugetTreeTest::CoverArrived, false);
	auto& Peek = AddPhase(Frightened, TEXT("PeekFromCover"), ETerSugetTreeAction::PeekFromCover);
	Reaction.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::GotoState, &Frightened);
	MoveToCover.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::GotoState, &Peek);
	Peek.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::GotoState, &MoveToCover);
	AddBehavior(TEXT("Startled"), TerCompanionTags::Behavior_Startled, ETerSugetTreeAction::Startled);
	const auto AddFollowSequence = [&](FName Name, FGameplayTag Tag)
	{
		auto& Parent = AddBehavior(Name, Tag, ETerSugetTreeAction::None);
		auto& Move = AddPhase(Parent, TEXT("MoveToWaitingPosition"), ETerSugetTreeAction::Follow);
		auto& Passing = AddPhase(Parent, TEXT("PassWaitingPosition"), ETerSugetTreeAction::FollowPassing);
		auto& Settling = AddPhase(Parent, TEXT("SettleAtWaitingPosition"), ETerSugetTreeAction::FollowSettling);
		Move.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::GotoState, &Passing);
		Passing.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::GotoState, &Settling);
		Settling.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::GotoState, &Move);
		auto& CancelArrival = Parent.AddTransition(EStateTreeTransitionTrigger::OnTick, EStateTreeTransitionType::GotoState, &Move);
		CancelArrival.Priority = EStateTreeTransitionPriority::High;
		CancelArrival.AddConditionWithOuter<FTerSugetBehaviorCondition>(&Parent).GetInstanceData().Test = ETerSugetTreeTest::FollowNeedsMove;
		Parent.AddTransition(EStateTreeTransitionTrigger::OnEvent, TerCompanionTags::Event_FollowInterrupted,
			EStateTreeTransitionType::GotoState, &Move).Priority = EStateTreeTransitionPriority::High;
	};
	AddFollowSequence(TEXT("CatchUp"), TerCompanionTags::Behavior_CatchUp);
	AddBehavior(TEXT("ReturnService"), TerCompanionTags::Behavior_ReturnToOwner, ETerSugetTreeAction::ReturnService);
	auto& Investigate = AddBehavior(TEXT("Investigate"), TerCompanionTags::Behavior_Investigate, ETerSugetTreeAction::None);
	auto& InterestWatch = Investigate.AddTask<FTerSugetActionTask>();
	InterestWatch.GetNode().bConsideredForCompletion = false;
	InterestWatch.GetInstanceData().Action = ETerSugetTreeAction::InterestWatch;
	auto& Approach = AddPhase(Investigate, TEXT("ApproachInterest"), ETerSugetTreeAction::InterestMove);
	Gate(Approach, ETerSugetTreeTest::InterestApproaching, true);
	auto& Perform = AddPhase(Investigate, TEXT("PerformInterest"), ETerSugetTreeAction::InterestPerform);
	Gate(Perform, ETerSugetTreeTest::InterestPerformReady, true);
	auto& Hop = AddPhase(Investigate, TEXT("RepositionInterest"), ETerSugetTreeAction::InterestHop);
	Approach.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::GotoState, &Perform);
	Perform.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::GotoState, &Hop);
	Hop.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::GotoState, &Perform);
	Investigate.AddTransition(EStateTreeTransitionTrigger::OnEvent, TerCompanionTags::Event_InterestChanged,
		EStateTreeTransitionType::GotoState, &Approach).Priority = EStateTreeTransitionPriority::High;
	auto& Idle = AddBehavior(TEXT("IdlePlay"), TerCompanionTags::Behavior_IdlePlay, ETerSugetTreeAction::None);
	auto& HomeApproach = Idle.AddChildState(TEXT("HomeApproach"));
	HomeApproach.AddTask<FTerSugetActionTask>().GetInstanceData().Action = ETerSugetTreeAction::IdleStage;
	HomeApproach.Tasks.Last().Instance.GetMutable<FTerSugetTreeNodeData>().IdleStage = ETerSugetIdleStage::HomeApproach;
	auto& InitialWatch = Idle.AddChildState(TEXT("InitialWatch"));
	InitialWatch.AddTask<FTerSugetActionTask>().GetInstanceData().Action = ETerSugetTreeAction::IdleStage;
	InitialWatch.Tasks.Last().Instance.GetMutable<FTerSugetTreeNodeData>().IdleStage = ETerSugetIdleStage::InitialWatch;
	auto& LeftApproach = Idle.AddChildState(TEXT("LeftApproach"));
	LeftApproach.AddTask<FTerSugetActionTask>().GetInstanceData().Action = ETerSugetTreeAction::IdleStage;
	LeftApproach.Tasks.Last().Instance.GetMutable<FTerSugetTreeNodeData>().IdleStage = ETerSugetIdleStage::LeftApproach;
	auto& LeftWatch = Idle.AddChildState(TEXT("LeftWatch"));
	LeftWatch.AddTask<FTerSugetActionTask>().GetInstanceData().Action = ETerSugetTreeAction::IdleStage;
	LeftWatch.Tasks.Last().Instance.GetMutable<FTerSugetTreeNodeData>().IdleStage = ETerSugetIdleStage::LeftWatch;
	auto& TiltWatch = Idle.AddChildState(TEXT("TiltWatch"));
	TiltWatch.AddTask<FTerSugetActionTask>().GetInstanceData().Action = ETerSugetTreeAction::IdleStage;
	TiltWatch.Tasks.Last().Instance.GetMutable<FTerSugetTreeNodeData>().IdleStage = ETerSugetIdleStage::TiltWatch;
	auto& RightApproach = Idle.AddChildState(TEXT("RightApproach"));
	RightApproach.AddTask<FTerSugetActionTask>().GetInstanceData().Action = ETerSugetTreeAction::IdleStage;
	RightApproach.Tasks.Last().Instance.GetMutable<FTerSugetTreeNodeData>().IdleStage = ETerSugetIdleStage::RightApproach;
	auto& RightWatch = Idle.AddChildState(TEXT("RightWatch"));
	RightWatch.AddTask<FTerSugetActionTask>().GetInstanceData().Action = ETerSugetTreeAction::IdleStage;
	RightWatch.Tasks.Last().Instance.GetMutable<FTerSugetTreeNodeData>().IdleStage = ETerSugetIdleStage::RightWatch;
	auto& LeftReturn = Idle.AddChildState(TEXT("LeftReturn"));
	LeftReturn.AddTask<FTerSugetActionTask>().GetInstanceData().Action = ETerSugetTreeAction::IdleStage;
	LeftReturn.Tasks.Last().Instance.GetMutable<FTerSugetTreeNodeData>().IdleStage = ETerSugetIdleStage::LeftReturn;
	auto& LeftReturnWatch = Idle.AddChildState(TEXT("LeftReturnWatch"));
	LeftReturnWatch.AddTask<FTerSugetActionTask>().GetInstanceData().Action = ETerSugetTreeAction::IdleStage;
	LeftReturnWatch.Tasks.Last().Instance.GetMutable<FTerSugetTreeNodeData>().IdleStage = ETerSugetIdleStage::LeftReturnWatch;
	auto& Charge = Idle.AddChildState(TEXT("Charge"));
	Charge.AddTask<FTerSugetActionTask>().GetInstanceData().Action = ETerSugetTreeAction::IdleStage;
	Charge.Tasks.Last().Instance.GetMutable<FTerSugetTreeNodeData>().IdleStage = ETerSugetIdleStage::Charge;
	auto& Retreat = Idle.AddChildState(TEXT("Retreat"));
	Retreat.AddTask<FTerSugetActionTask>().GetInstanceData().Action = ETerSugetTreeAction::IdleStage;
	Retreat.Tasks.Last().Instance.GetMutable<FTerSugetTreeNodeData>().IdleStage = ETerSugetIdleStage::Retreat;
	auto& DazedWatch = Idle.AddChildState(TEXT("DazedWatch"));
	DazedWatch.AddTask<FTerSugetActionTask>().GetInstanceData().Action = ETerSugetTreeAction::IdleStage;
	DazedWatch.Tasks.Last().Instance.GetMutable<FTerSugetTreeNodeData>().IdleStage = ETerSugetIdleStage::DazedWatch;
	auto& AngryWatch = Idle.AddChildState(TEXT("AngryWatch"));
	AngryWatch.AddTask<FTerSugetActionTask>().GetInstanceData().Action = ETerSugetTreeAction::IdleStage;
	AngryWatch.Tasks.Last().Instance.GetMutable<FTerSugetTreeNodeData>().IdleStage = ETerSugetIdleStage::AngryWatch;
	auto& AfterDoubleWatch = Idle.AddChildState(TEXT("AfterDoubleWatch"));
	AfterDoubleWatch.AddTask<FTerSugetActionTask>().GetInstanceData().Action = ETerSugetTreeAction::IdleStage;
	AfterDoubleWatch.Tasks.Last().Instance.GetMutable<FTerSugetTreeNodeData>().IdleStage = ETerSugetIdleStage::AfterDoubleWatch;
	auto& Bounce = Idle.AddChildState(TEXT("Bounce"));
	Bounce.AddTask<FTerSugetActionTask>().GetInstanceData().Action = ETerSugetTreeAction::IdleStage;
	Bounce.Tasks.Last().Instance.GetMutable<FTerSugetTreeNodeData>().IdleStage = ETerSugetIdleStage::Bounce;
	auto& Leave = Idle.AddChildState(TEXT("Leave"));
	Leave.AddTask<FTerSugetActionTask>().GetInstanceData().Action = ETerSugetTreeAction::IdleStage;
	Leave.Tasks.Last().Instance.GetMutable<FTerSugetTreeNodeData>().IdleStage = ETerSugetIdleStage::Leave;
	auto& AwayWait = Idle.AddChildState(TEXT("AwayWait"));
	AwayWait.AddTask<FTerSugetActionTask>().GetInstanceData().Action = ETerSugetTreeAction::IdleStage;
	AwayWait.Tasks.Last().Instance.GetMutable<FTerSugetTreeNodeData>().IdleStage = ETerSugetIdleStage::AwayWait;
	auto& GlanceTurn = Idle.AddChildState(TEXT("GlanceTurn"));
	GlanceTurn.AddTask<FTerSugetActionTask>().GetInstanceData().Action = ETerSugetTreeAction::IdleStage;
	GlanceTurn.Tasks.Last().Instance.GetMutable<FTerSugetTreeNodeData>().IdleStage = ETerSugetIdleStage::GlanceTurn;
	auto& GlanceHold = Idle.AddChildState(TEXT("GlanceHold"));
	GlanceHold.AddTask<FTerSugetActionTask>().GetInstanceData().Action = ETerSugetTreeAction::IdleStage;
	GlanceHold.Tasks.Last().Instance.GetMutable<FTerSugetTreeNodeData>().IdleStage = ETerSugetIdleStage::GlanceHold;
	auto& ReturnFront = Idle.AddChildState(TEXT("ReturnFront"));
	ReturnFront.AddTask<FTerSugetActionTask>().GetInstanceData().Action = ETerSugetTreeAction::IdleStage;
	ReturnFront.Tasks.Last().Instance.GetMutable<FTerSugetTreeNodeData>().IdleStage = ETerSugetIdleStage::ReturnFront;
	auto& FinalAngryWatch = Idle.AddChildState(TEXT("FinalAngryWatch"));
	FinalAngryWatch.AddTask<FTerSugetActionTask>().GetInstanceData().Action = ETerSugetTreeAction::IdleStage;
	FinalAngryWatch.Tasks.Last().Instance.GetMutable<FTerSugetTreeNodeData>().IdleStage = ETerSugetIdleStage::FinalAngryWatch;
	auto& FinalDazedWatch = Idle.AddChildState(TEXT("FinalDazedWatch"));
	FinalDazedWatch.AddTask<FTerSugetActionTask>().GetInstanceData().Action = ETerSugetTreeAction::IdleStage;
	FinalDazedWatch.Tasks.Last().Instance.GetMutable<FTerSugetTreeNodeData>().IdleStage = ETerSugetIdleStage::FinalDazedWatch;
	auto& SadWatch = Idle.AddChildState(TEXT("SadWatch"));
	SadWatch.AddTask<FTerSugetActionTask>().GetInstanceData().Action = ETerSugetTreeAction::IdleStage;
	SadWatch.Tasks.Last().Instance.GetMutable<FTerSugetTreeNodeData>().IdleStage = ETerSugetIdleStage::SadWatch;
	auto& GroundApproach = Idle.AddChildState(TEXT("GroundApproach"));
	GroundApproach.AddTask<FTerSugetActionTask>().GetInstanceData().Action = ETerSugetTreeAction::IdleStage;
	GroundApproach.Tasks.Last().Instance.GetMutable<FTerSugetTreeNodeData>().IdleStage = ETerSugetIdleStage::GroundApproach;
	auto& GroundPlay = Idle.AddChildState(TEXT("GroundPlay"));
	GroundPlay.AddTask<FTerSugetActionTask>().GetInstanceData().Action = ETerSugetTreeAction::IdleStage;
	GroundPlay.Tasks.Last().Instance.GetMutable<FTerSugetTreeNodeData>().IdleStage = ETerSugetIdleStage::GroundPlay;
	auto& ReturnHome = Idle.AddChildState(TEXT("ReturnHome"));
	ReturnHome.AddTask<FTerSugetActionTask>().GetInstanceData().Action = ETerSugetTreeAction::IdleStage;
	ReturnHome.Tasks.Last().Instance.GetMutable<FTerSugetTreeNodeData>().IdleStage = ETerSugetIdleStage::ReturnHome;
	HomeApproach.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::GotoState, &InitialWatch);
	InitialWatch.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::GotoState, &LeftApproach);
	LeftApproach.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::GotoState, &LeftWatch);
	LeftWatch.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::GotoState, &TiltWatch);
	TiltWatch.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::GotoState, &RightApproach);
	RightApproach.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::GotoState, &RightWatch);
	RightWatch.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::GotoState, &LeftReturn);
	LeftReturn.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::GotoState, &LeftReturnWatch);
	LeftReturnWatch.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::GotoState, &Charge);
	Charge.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::GotoState, &Retreat);
	DazedWatch.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::GotoState, &AngryWatch);
	AngryWatch.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::GotoState, &Charge);
	AfterDoubleWatch.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::GotoState, &Bounce);
	Bounce.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::GotoState, &Leave);
	Leave.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::GotoState, &AwayWait);
	AwayWait.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::GotoState, &GlanceTurn);
	GlanceTurn.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::GotoState, &GlanceHold);
	GlanceHold.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::GotoState, &ReturnFront);
	ReturnFront.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::GotoState, &Charge);
	FinalAngryWatch.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::GotoState, &FinalDazedWatch);
	FinalDazedWatch.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::GotoState, &SadWatch);
	SadWatch.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::GotoState, &GroundApproach);
	GroundApproach.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::GotoState, &GroundPlay);

	const auto BumpBranch = [&](int32 Count, UStateTreeState& Target)
	{
		auto& Transition = Retreat.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::GotoState, &Target);
		auto& Condition = Transition.AddConditionWithOuter<FTerSugetBehaviorCondition>(&Retreat).GetInstanceData();
		Condition.Test = ETerSugetTreeTest::BumpCount;
		Condition.BumpCount = Count;
	};
	BumpBranch(1, DazedWatch);
	BumpBranch(2, Charge);
	BumpBranch(3, AfterDoubleWatch);
	Retreat.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::GotoState, &FinalAngryWatch);
	ReturnHome.AddTransition(EStateTreeTransitionTrigger::OnStateCompleted, EStateTreeTransitionType::GotoState, &Root);
	auto& ReturnOnInput = Idle.AddTransition(EStateTreeTransitionTrigger::OnTick, EStateTreeTransitionType::GotoState, &ReturnHome);
	ReturnOnInput.Priority = EStateTreeTransitionPriority::High;
	ReturnOnInput.AddConditionWithOuter<FTerSugetBehaviorCondition>(&Idle).GetInstanceData().Test = ETerSugetTreeTest::IdleReturnRequested;
	AddFollowSequence(TEXT("Follow"), TerCompanionTags::Behavior_Follow);
	AddFollowSequence(TEXT("WaitingForRequest"), FGameplayTag());

	FStateTreeCompilerLog Log;
	if (!UStateTreeEditingSubsystem::CompileStateTree(Tree, Log))
	{
		Log.DumpToLog(LogTemp);
		return nullptr;
	}
	if (bNewAsset) FAssetRegistryModule::AssetCreated(Tree);
	Tree->MarkPackageDirty();
	return Tree;
#else
	return nullptr;
#endif
}
