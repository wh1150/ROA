// Copyright Epic Games, Inc. All Rights Reserved.
#include "Companion/StateTree/TerSugetStateTreeNodes.h"
#include "Companion/TerCompanionMovementComponent.h"
#include "Companion/TerCompanionTags.h"
#include "Character/Suget/TerSugetFaceComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "StateTreeExecutionContext.h"

// StateTree nodes own arbitration; the pawn retains requests, action primitives and BP presentation defaults.
struct FTerSugetStateTreeAccess
{
	static const FTerCompanionBehaviorRequest* FindRequest(const ATerSuget& Suget, FGameplayTag Behavior)
	{
		const FTerCompanionBehaviorRequest* Best = nullptr;
		float BestScore = -BIG_NUMBER;
		for (const auto& Pair : Suget.BehaviorRequests)
		{
			if (Pair.Value.BehaviorTag == Behavior && Suget.IsBehaviorRequestValid(Pair.Value))
			{
				const float Score = Suget.ScoreBehaviorRequest(Pair.Value);
				if (Score > BestScore) { Best = &Pair.Value; BestScore = Score; }
			}
		}
		return Best;
	}

	static bool IsEligible(const ATerSuget& Suget, const FTerCompanionBehaviorRequest& Candidate)
	{
		const auto& Active = Suget.ActiveBehaviorRequest;
		if (Candidate.RequestId == Active.RequestId || !Active.BehaviorTag.IsValid() ||
			!Suget.BehaviorRequests.Contains(Active.RequestId) || !Suget.IsBehaviorRequestValid(Active))
		{
			return true;
		}
		const auto* Policy = Suget.FindBehaviorPolicy(Active.BehaviorTag);
		if (!Policy) return true;
		return Policy->bInterruptible &&
			Suget.GetWorld()->GetTimeSeconds() - Suget.ActiveBehaviorStartedAt >= Policy->MinimumActiveTime &&
			Suget.ScoreBehaviorRequest(Candidate) >= Suget.ScoreBehaviorRequest(Active) + Policy->SwitchThreshold;
	}

	static bool NeedsReselect(const ATerSuget& Suget)
	{
		const auto& Active = Suget.ActiveBehaviorRequest;
		if (!Active.BehaviorTag.IsValid())
		{
			for (const auto& Pair : Suget.BehaviorRequests)
				if (Suget.IsBehaviorRequestValid(Pair.Value) && Suget.ScoreBehaviorRequest(Pair.Value) > -BIG_NUMBER) return true;
			return false;
		}
		if (!Suget.BehaviorRequests.Contains(Active.RequestId) || !Suget.IsBehaviorRequestValid(Active)) return true;
		for (const auto& Pair : Suget.BehaviorRequests)
		{
			if (Suget.IsBehaviorRequestValid(Pair.Value) && IsEligible(Suget, Pair.Value) &&
				Suget.ScoreBehaviorRequest(Pair.Value) > Suget.ScoreBehaviorRequest(Active)) return true;
		}
		return false;
	}

	static float Priority(const ATerSuget& Suget, FGameplayTag Behavior)
	{
		const auto* Request = FindRequest(Suget, Behavior);
		const float Score = Request ? Suget.ScoreBehaviorRequest(*Request) : -BIG_NUMBER;
		// StateTree considerations are normalized. This monotonic mapping preserves policy ordering.
		return Score >= 0.0f ? 0.5f + 0.5f * Score / (1.0f + Score) : 0.5f / (1.0f - Score);
	}

	static void Activate(ATerSuget& Suget, FGameplayTag Behavior)
	{
		const auto* Request = FindRequest(Suget, Behavior);
		const FTerCompanionBehaviorRequest NewRequest = Request ? *Request : FTerCompanionBehaviorRequest();
		if (Suget.ActiveBehaviorRequest.RequestId != NewRequest.RequestId)
			Suget.ChangeActiveBehavior(NewRequest);
	}

	static bool IsBlocked(const ATerSuget& Suget)
	{
		return !IsValid(Suget.GetCompanionLeader()) || Suget.GetWorld()->GetTimeSeconds() < Suget.HitReactionUntil;
	}

	static bool IsAtCover(const ATerSuget& Suget)
	{
		return Suget.bUsingPeekCover && Suget.CoverWaypointIndex == Suget.ActiveCover.MoveWaypoints.Num() - 1 &&
			Suget.GetCompanionMovement()->IsAtPreciseLocation(Suget.HideLocation);
	}

	static void TickDeadlines(ATerSuget& Suget)
	{
		struct FPendingCallback { double* ReadyAt; void (ATerSuget::*Callback)(); };
		FPendingCallback Pending[] = {
			{&Suget.DistractionReadyAt, &ATerSuget::RealizeLeaderIsGone},
			{&Suget.StartledReadyAt, &ATerSuget::FinishStartledReaction},
			{&Suget.ServiceReactionReadyAt, &ATerSuget::BeginServiceReturn},
			{&Suget.EncounterRecoveryReadyAt, &ATerSuget::FinishEncounterRecovery}};
		const double Now = Suget.GetWorld()->GetTimeSeconds();
		for (int32 Count = 0; Count < UE_ARRAY_COUNT(Pending); ++Count)
		{
			FPendingCallback* Next = nullptr;
			for (auto& Item : Pending)
				if (*Item.ReadyAt >= 0.0 && *Item.ReadyAt <= Now && (!Next || *Item.ReadyAt < *Next->ReadyAt)) Next = &Item;
			if (!Next) break;
			*Next->ReadyAt = -1.0;
			(Suget.*Next->Callback)();
		}
	}

	static void EnterInterestPhase(ATerSuget& Suget, ETerSugetTreeAction Action)
	{
		if (Action == ETerSugetTreeAction::InterestHop && !Suget.bMovingBetweenInterestPoints)
		{
			Suget.bMovingBetweenInterestPoints = true;
			Suget.InterestOrbitAngle = FMath::Fmod(Suget.InterestOrbitAngle + FMath::Clamp(Suget.InterestOrbitStepAngle, 1.0f, 90.0f), 360.0f);
			Suget.CurrentInterestHeight = FMath::FRandRange(FMath::Min(Suget.InterestMinimumHeight, Suget.InterestHeight), Suget.InterestHeight);
			if (auto* Animation = Suget.GetInterestAnimation()) Suget.SugetMesh->PlayAnimation(Animation, true);
		}
		if (Action == ETerSugetTreeAction::InterestPerform)
		{
			if (Suget.bMovingBetweenInterestPoints)
			{
				const auto* Presentation = Suget.StatePresentations.Find(ETerSugetPresentationState::OrbitInterest);
				Suget.InterestAnimationIndex = (Suget.InterestAnimationIndex + 1) % 3;
				if (Suget.InterestAnimationIndex == 1 && (!Presentation || !Presentation->AlternateAnimation)) Suget.InterestAnimationIndex = 2;
				if (Suget.InterestAnimationIndex == 2 && (!Presentation || !Presentation->ThirdAnimation)) Suget.InterestAnimationIndex = 0;
			}
			Suget.bOrbitingInterest = true;
			Suget.bMovingBetweenInterestPoints = false;
			Suget.bInterestActionStarted = false;
			Suget.GetCompanionMovement()->ClearMoveGoal();
			Suget.GetCompanionMovement()->StopMovementImmediately();
		}
	}

	static void EnterFollowPhase(ATerSuget& Suget, ETerSugetTreeAction Action)
	{
		if (Action == ETerSugetTreeAction::Follow)
		{
			Suget.FollowArrivalPhase = ATerSuget::EFollowArrivalPhase::None;
		}
		else if (Action == ETerSugetTreeAction::FollowPassing)
		{
			Suget.FollowArrivalPhase = ATerSuget::EFollowArrivalPhase::Passing;
			Suget.FollowArrivalAnchor = Suget.GetFollowLocation();
			Suget.FollowOvershootGoal = Suget.FollowArrivalAnchor + Suget.GetCompanionMovement()->Velocity.GetSafeNormal() * Suget.FollowOvershootDistance;
			Suget.FollowArrivalElapsed = 0.0f;
			Suget.GetCompanionMovement()->SetSoftMoveGoal(Suget.FollowOvershootGoal, Suget.FollowBrakingDistance);
		}
		else if (Action == ETerSugetTreeAction::FollowSettling)
		{
			Suget.FollowArrivalPhase = ATerSuget::EFollowArrivalPhase::Returning;
			Suget.GetCompanionMovement()->MaxSpeed = FMath::Min(Suget.GetCompanionMovement()->MaxSpeed, 60.0f);
			Suget.GetCompanionMovement()->SetSoftMoveGoal(Suget.GetFollowLocation(), 60.0f, 60.0f);
		}
	}

	static void EnterIdleStage(ATerSuget& Suget, ETerSugetIdleStage Stage)
	{
		if (Suget.IdlePlayAction == ETerSugetIdlePlay::None)
		{
			Suget.IdlePlayAction = ETerSugetIdlePlay::BodyBump;
			Suget.IdleBumpCount = 0;
			const FRotator Facing = Suget.GetLeaderFacingRotation();
			Suget.IdlePlayForward = Facing.Vector();
			Suget.IdleBumpSide = Facing.RotateVector(FVector::RightVector);
			if (auto* Face = Suget.FindComponentByClass<UTerSugetFaceComponent>())
				Suget.PreIdlePlayExpression = Face->PresetName;
		}
		if (Stage == ETerSugetIdleStage::ReturnHome) Suget.bIdleReturnRequested = false;
		Suget.SetIdleBumpStage(Stage);
	}

	static bool Test(const ATerSuget& Suget, const FTerSugetTreeNodeData& Data)
	{
		switch (Data.Test)
		{
		case ETerSugetTreeTest::BehaviorEligible:
			if (const auto* Request = FindRequest(Suget, Data.Behavior)) return IsEligible(Suget, *Request);
			return false;
		case ETerSugetTreeTest::ReselectBehavior: return NeedsReselect(Suget);
		case ETerSugetTreeTest::IdleReturnRequested: return Suget.bIdleReturnRequested;
		case ETerSugetTreeTest::BumpCount: return Suget.IdleBumpCount == Data.BumpCount;
		case ETerSugetTreeTest::EncounterReactionActive: return (Suget.GetWorld()->GetTimeSeconds() < Suget.EncounterStartReactionUntil) == Data.bExpected;
		case ETerSugetTreeTest::CoverArrived: return IsAtCover(Suget) == Data.bExpected;
		case ETerSugetTreeTest::InterestApproaching: return (!Suget.bOrbitingInterest) == Data.bExpected;
		case ETerSugetTreeTest::InterestHopping: return Suget.bMovingBetweenInterestPoints == Data.bExpected;
		case ETerSugetTreeTest::InterestPerformReady:
			return (!Suget.bMovingBetweenInterestPoints || Suget.GetCompanionMovement()->IsAtMoveGoal()) == Data.bExpected;
		case ETerSugetTreeTest::FollowNeedsMove:
			return Suget.FollowArrivalPhase != ATerSuget::EFollowArrivalPhase::None &&
				(Suget.bReturningViaLastSeenLocation || FVector::DistSquared(Suget.GetFollowLocation(), Suget.FollowArrivalAnchor) > FMath::Square(100.0f));
		}
		return false;
	}

	static EStateTreeRunStatus Execute(ATerSuget& Suget, FTerSugetTreeNodeData& Data, float DeltaTime)
	{
		if (Data.Action == ETerSugetTreeAction::Timers)
		{
			TickDeadlines(Suget);
			return EStateTreeRunStatus::Running;
		}
		if (DeltaTime <= 0.0f || IsBlocked(Suget)) return EStateTreeRunStatus::Running;
		switch (Data.Action)
		{
		case ETerSugetTreeAction::None: break;
		case ETerSugetTreeAction::Prepare: Suget.PrepareCurrentBehavior(DeltaTime); break;
		case ETerSugetTreeAction::Follow:
		case ETerSugetTreeAction::FollowPassing:
		case ETerSugetTreeAction::FollowSettling:
			if (!Data.bInitialized) { EnterFollowPhase(Suget, Data.Action); Data.bInitialized = true; }
			if (Suget.UpdateFollowBehavior(DeltaTime))
			{
				Suget.UpdateCoverPresentation(DeltaTime, false);
				return EStateTreeRunStatus::Succeeded;
			}
			break;
		case ETerSugetTreeAction::ReturnService: Suget.UpdateServiceBehavior(); break;
		case ETerSugetTreeAction::Timers: break;
		case ETerSugetTreeAction::InterestWatch:
			if (FVector::DistSquared(Suget.GetActorLocation(), Suget.GetCompanionLeader()->GetActorLocation()) > FMath::Square(Suget.InterestAbandonDistance))
				Suget.StartDelayedInterestBreak();
			else if (Suget.bDistractionTimerActive)
			{
				Suget.bDistractionTimerActive = false;
				Suget.DistractionReadyAt = -1.0;
			}
			break;
		case ETerSugetTreeAction::InterestMove:
		case ETerSugetTreeAction::InterestHop:
			if (!Data.bInitialized) { EnterInterestPhase(Suget, Data.Action); Data.bInitialized = true; }
			if (Suget.UpdateInvestigateMovement()) return EStateTreeRunStatus::Succeeded;
			if (!IsValid(Suget.InterestTarget)) return EStateTreeRunStatus::Failed;
			break;
		case ETerSugetTreeAction::InterestPerform:
			if (!Data.bInitialized) { EnterInterestPhase(Suget, Data.Action); Data.bInitialized = true; }
			Suget.GetCompanionMovement()->ClearMoveGoal();
			Suget.GetCompanionMovement()->StopMovementImmediately();
			if (Suget.bInterestActionStarted && !Suget.SugetMesh->IsPlaying()) return EStateTreeRunStatus::Succeeded;
			break;
		case ETerSugetTreeAction::EncounterReaction:
			Suget.GetCompanionMovement()->ClearMoveGoal();
			Suget.GetCompanionMovement()->StopMovementImmediately();
			Suget.UpdateCoverPresentation(DeltaTime, false);
			return Suget.GetWorld()->GetTimeSeconds() >= Suget.EncounterStartReactionUntil ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
		case ETerSugetTreeAction::MoveToCover:
		case ETerSugetTreeAction::PeekFromCover:
			Suget.UpdateFrightenedBehavior(DeltaTime);
			Suget.UpdateCoverPresentation(DeltaTime, true);
			if (IsAtCover(Suget) == (Data.Action == ETerSugetTreeAction::MoveToCover)) return EStateTreeRunStatus::Succeeded;
			return EStateTreeRunStatus::Running;
		case ETerSugetTreeAction::Startled:
			Suget.GetCompanionMovement()->ClearMoveGoal();
			Suget.GetCompanionMovement()->StopMovementImmediately();
			break;
		case ETerSugetTreeAction::IdleStage:
			if (!Data.bInitialized) { EnterIdleStage(Suget, Data.IdleStage); Data.bInitialized = true; }
			if (Suget.UpdateIdlePlay(DeltaTime))
			{
				Suget.UpdateCoverPresentation(DeltaTime, false);
				return EStateTreeRunStatus::Succeeded;
			}
			break;
		}
		if (Data.Action != ETerSugetTreeAction::Prepare && Data.Action != ETerSugetTreeAction::None)
			Suget.UpdateCoverPresentation(DeltaTime, false);
		return EStateTreeRunStatus::Running;
	}
};

EStateTreeRunStatus FTerSugetActionTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	auto* Suget = Cast<ATerSuget>(Context.GetOwner());
	if (!Suget) return EStateTreeRunStatus::Failed;
	auto& Data = Context.GetInstanceData(*this);
	if (Data.bActivateBehavior) FTerSugetStateTreeAccess::Activate(*Suget, Data.Behavior);
	Data.bInitialized = false;
	if (Data.Action == ETerSugetTreeAction::IdleStage && !FTerSugetStateTreeAccess::IsBlocked(*Suget))
	{
		FTerSugetStateTreeAccess::EnterIdleStage(*Suget, Data.IdleStage);
		Data.bInitialized = true;
	}
	else if (!FTerSugetStateTreeAccess::IsBlocked(*Suget))
	{
		FTerSugetStateTreeAccess::EnterInterestPhase(*Suget, Data.Action);
		FTerSugetStateTreeAccess::EnterFollowPhase(*Suget, Data.Action);
		Data.bInitialized = true;
	}
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FTerSugetActionTask::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	auto* Suget = Cast<ATerSuget>(Context.GetOwner());
	return Suget ? FTerSugetStateTreeAccess::Execute(*Suget, Context.GetInstanceData(*this), DeltaTime) : EStateTreeRunStatus::Failed;
}

bool FTerSugetBehaviorCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const auto* Suget = Cast<ATerSuget>(Context.GetOwner());
	return Suget && FTerSugetStateTreeAccess::Test(*Suget, Context.GetInstanceData(*this));
}

float FTerSugetBehaviorPriority::GetScore(FStateTreeExecutionContext& Context) const
{
	const auto* Suget = Cast<ATerSuget>(Context.GetOwner());
	return Suget ? FTerSugetStateTreeAccess::Priority(*Suget, Context.GetInstanceData(*this).Behavior) : 0.0f;
}
