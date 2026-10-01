#include "Boss/BossStateTreeTasks.h"

#include "Boss/BossAIController.h"
#include "Boss/BossBaseCharacter.h"
#include "Boss/BossPatternSelectorComponent.h"
#include "AbilitySystemComponent.h"
#include "StateTreeExecutionContext.h"

EStateTreeRunStatus FBossAttackTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.AbilityHandle = FGameplayAbilitySpecHandle();
	ABossBaseCharacter* Boss = Data.AIController ? Cast<ABossBaseCharacter>(Data.AIController->GetPawn()) : nullptr;
	if (!Boss || !IsValid(Data.AIController->TargetActor))
	{
		return EStateTreeRunStatus::Failed;
	}
	Data.AIController->StopMovement();
	UBossPatternData* Pattern = Boss->PatternSelector->SelectPattern(Data.AIController->DistanceToTarget);
	return Boss->ActivatePattern(Pattern, Data.AbilityHandle) ? EStateTreeRunStatus::Running : EStateTreeRunStatus::Failed;
}

EStateTreeRunStatus FBossAttackTask::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	const ABossBaseCharacter* Boss = Data.AIController ? Cast<ABossBaseCharacter>(Data.AIController->GetPawn()) : nullptr;
	if (!Boss || !IsValid(Data.AIController->TargetActor) || Boss->IsDead() || Boss->IsStaggered())
	{
		return EStateTreeRunStatus::Failed;
	}
	const FGameplayAbilitySpec* Spec = Boss->GetAbilitySystemComponent()->FindAbilitySpecFromHandle(Data.AbilityHandle);
	if (Spec && Spec->IsActive())
	{
		return EStateTreeRunStatus::Running;
	}
	return Boss->WasLastPatternCancelled() ? EStateTreeRunStatus::Failed : EStateTreeRunStatus::Succeeded;
}

void FBossAttackTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (ABossBaseCharacter* Boss = Data.AIController ? Cast<ABossBaseCharacter>(Data.AIController->GetPawn()) : nullptr)
	{
		Boss->GetAbilitySystemComponent()->CancelAbilityHandle(Data.AbilityHandle);
	}
}
