// Copyright Epic Games, Inc. All Rights Reserved.
#include "Companion/StateTree/TerSugetStateTreeComponent.h"
#include "StateTree.h"

UTerSugetStateTreeComponent::UTerSugetStateTreeComponent()
{
	SetStartLogicAutomatically(false);
	BehaviorDefinition = TSoftObjectPtr<UStateTree>(FSoftObjectPath(TEXT("/Game/Ter/Companion/StateTree/ST_Suget.ST_Suget")));
}

void UTerSugetStateTreeComponent::StartBehavior()
{
	SetStateTree(BehaviorDefinition.LoadSynchronous());
	StartLogic();
	// The pawn controls ordering and freezing; never run a second component tick.
	SetComponentTickEnabled(false);
}

void UTerSugetStateTreeComponent::SelectBehavior()
{
	if (IsRunning() && !IsPaused())
	{
		Super::TickComponent(0.0f, LEVELTICK_All, nullptr);
		SetComponentTickEnabled(false);
	}
}

void UTerSugetStateTreeComponent::TickBehavior(float DeltaSeconds)
{
	if (IsRunning() && !IsPaused())
	{
		Super::TickComponent(DeltaSeconds, LEVELTICK_All, nullptr);
		SetComponentTickEnabled(false);
	}
}
