// Copyright Epic Games, Inc. All Rights Reserved.
#include "Companion/StateTree/TerSugetStateTreeComponent.h"
#include "StateTree.h"
#include "StateTreeExecutionContext.h"

UTerSugetStateTreeComponent::UTerSugetStateTreeComponent()
{
	SetStartLogicAutomatically(false);
	BehaviorDefinition = TSoftObjectPtr<UStateTree>(FSoftObjectPath(TEXT("/Game/Ter/Companion/StateTree/ST_Suget.ST_Suget")));
}

TArray<FName> UTerSugetStateTreeComponent::GetBehaviorStates() const
{
	if (!IsValid(GetOwner()) || !StateTreeRef.IsValid())
	{
		return {};
	}
	// 컴포넌트의 디버거 전용 래퍼 대신 동일한 읽기 전용 런타임 조회를 사용한다.
	return FConstStateTreeExecutionContextView(
		*GetOwner(), *StateTreeRef.GetStateTree(), InstanceData).Get().GetActiveStateNames();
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
