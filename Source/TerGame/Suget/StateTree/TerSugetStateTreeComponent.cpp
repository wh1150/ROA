// Copyright Epic Games, Inc. All Rights Reserved.
#include "Suget/StateTree/TerSugetStateTreeComponent.h"
#include "StateTree.h"
#include "StateTreeExecutionContext.h"

UTerSugetStateTreeComponent::UTerSugetStateTreeComponent()
{
	SetStartLogicAutomatically(false);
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
	SetStateTree(BehaviorDefinition.Get());
	StartLogic();
	// The pawn controls ordering and freezing; never run a second component tick.
	SetComponentTickEnabled(false);
}

// 시간을 진행시키지 않고 현재 행동 요청에 따른 전환을 평가한다.
void UTerSugetStateTreeComponent::SelectBehavior()
{
	if (IsRunning() && !IsPaused())
	{
		Super::TickComponent(0.0f, LEVELTICK_All, nullptr);
		SetComponentTickEnabled(false);
	}
}

// 수젯 Tick이 피격·핑 처리를 끝낸 뒤 실제 경과 시간으로 행동을 진행한다.
void UTerSugetStateTreeComponent::TickBehavior(float DeltaSeconds)
{
	if (IsRunning() && !IsPaused())
	{
		Super::TickComponent(DeltaSeconds, LEVELTICK_All, nullptr);
		SetComponentTickEnabled(false);
	}
}
