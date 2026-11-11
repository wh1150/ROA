#include "Boss/Stalker/TerStalkerBellyDropAbility.h"

#include "Boss/TerBossAIController.h"
#include "Boss/TerBossBaseCharacter.h"
#include "Boss/TerBossGameplayTags.h"
#include "Engine/World.h"
#include "TimerManager.h"

void UStalkerBellyDropAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	if (!IsActive() || !bFollowTarget) { return; }
	if (const AActor* Avatar = GetAvatarActorFromActorInfo())
	{
		// 이동 입력은 매 프레임 소비되므로 매 틱 한 번씩 넣는다(레그스탭과 같은 방식).
		bFollowing = true;
		FollowTimer = Avatar->GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::UpdateFollow);
	}
}

void UStalkerBellyDropAbility::EndAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility, bool bWasCancelled)
{
	StopFollow();
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UStalkerBellyDropAbility::HandleBossEvent(const FGameplayEventData& EventData)
{
	Super::HandleBossEvent(EventData);
	if (EventData.EventTag == BossGameplayTags::Event_Commit || EventData.EventTag == BossGameplayTags::Event_Recovery)
	{
		StopFollow();
	}
}

void UStalkerBellyDropAbility::UpdateFollow()
{
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	const ABossAIController* AI = Boss ? Cast<ABossAIController>(Boss->GetController()) : nullptr;
	if (!bFollowing || !IsActive() || !Boss || !AI || !IsValid(AI->TargetActor) || Boss->IsDead() || Boss->IsStaggered())
	{
		StopFollow();
		return;
	}
	const FVector ToTarget = AI->TargetActor->GetActorLocation() - Boss->GetActorLocation();
	if (ToTarget.Size2D() > StopRadius)
	{
		// 패턴 중에는 몸 회전이 꺼져 있으므로 방향 그대로 옆/뒤로도 걷는다.
		Boss->AddMovementInput(ToTarget.GetSafeNormal2D(), 1.0f);
	}
	FollowTimer = Boss->GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::UpdateFollow);
}

void UStalkerBellyDropAbility::StopFollow()
{
	bFollowing = false;
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(FollowTimer);
	}
}
