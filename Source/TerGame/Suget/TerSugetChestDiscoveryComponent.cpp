// Copyright Epic Games, Inc. All Rights Reserved.

#include "Suget/TerSugetChestDiscoveryComponent.h"

#include "Suget/TerSuget.h"
#include "Suget/TerCompanionMovementComponent.h"
#include "Suget/TerCompanionTags.h"
#include "Suget/StateTree/TerSugetStateTreeComponent.h"

void UTerSugetChestDiscoveryComponent::NoticeInteractable(AActor* Interactable, FVector InterestLocation, FName RequestId)
{
	ATerSuget& Suget = *CastChecked<ATerSuget>(GetOwner());
	if (!IsValid(Interactable) || !Suget.CanNoticeInterestSource() || !Suget.IsInterestSourceVisible(Interactable))
	{
		return;
	}

	Suget.InterestTarget = Interactable;
	InterestVisibilityElapsed = 0.0f;
	Suget.UpdateLeaderSightMemory();
	Suget.CachedInterestLocation = InterestLocation;
	const FVector ToSuget = Suget.GetActorLocation() - Suget.GetCurrentInterestLocation();
	Suget.InterestOrbitAngle = ToSuget.Rotation().Yaw;
	Suget.CurrentInterestHeight = FMath::FRandRange(FMath::Min(Suget.InterestMinimumHeight, Suget.InterestHeight), Suget.InterestHeight);
	Suget.bOrbitingInterest = false;
	Suget.bMovingBetweenInterestPoints = false;
	Suget.bInterestActionStarted = false;
	Suget.InterestAnimationIndex = 0;
	Suget.bDistractionTimerActive = false;
	Suget.DistractionReadyAt = -1.0;

	FTerCompanionBehaviorRequest InterestRequest;
	InterestRequest.RequestId = RequestId;
	InterestRequest.BehaviorTag = TerCompanionTags::Behavior_Investigate;
	InterestRequest.TargetActor = Interactable;
	InterestRequest.TargetLocation = InterestLocation;
	InterestRequest.bUseTargetLocation = true;
	Suget.SubmitBehaviorRequest(InterestRequest);
	if (Suget.BehaviorStateTree->IsRunning()) Suget.BehaviorStateTree->SendStateTreeEvent(TerCompanionTags::Event_InterestChanged);
}

void UTerSugetChestDiscoveryComponent::UpdateInterestSight(float DeltaSeconds, FName RequestId)
{
	ATerSuget& Suget = *CastChecked<ATerSuget>(GetOwner());
	InterestVisibilityElapsed += DeltaSeconds;
	if (InterestVisibilityElapsed < 0.2f) return;
	InterestVisibilityElapsed = 0.0f;
	if (Suget.InterestTarget && (!IsValid(Suget.GetCompanionLeader()) ||
		!Suget.IsInterestSourceVisible(Suget.InterestTarget)))
	{
		const bool bWasInvestigating = Suget.GetActiveBehaviorTag() == TerCompanionTags::Behavior_Investigate;
		Suget.RemoveBehaviorRequest(RequestId);
		Suget.InterestTarget = nullptr;
		Suget.bOrbitingInterest = false;
		Suget.bMovingBetweenInterestPoints = false;
		Suget.bInterestActionStarted = false;
		if (bWasInvestigating) Suget.GetCompanionMovement()->StopMovementImmediately();
	}
}
