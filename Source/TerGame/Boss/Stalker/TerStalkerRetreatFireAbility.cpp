#include "Boss/Stalker/TerStalkerRetreatFireAbility.h"

#include "Boss/TerBossAIController.h"
#include "Boss/TerBossBaseCharacter.h"
#include "Boss/TerBossGameplayTags.h"

void UStalkerRetreatFireAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	bMoving = false;
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
}

void UStalkerRetreatFireAbility::UpdateWindupApproach(float DeltaSeconds)
{
	Super::UpdateWindupApproach(DeltaSeconds);
	if (!IsActive() || bMoving) { return; }
	const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	const ABossAIController* AI = Boss ? Cast<ABossAIController>(Boss->GetController()) : nullptr;
	if (!AI || !IsValid(AI->TargetActor)) { return; }
	// 이동 구간 시작 때 몸 기준 방향으로 월드 방향이 정해진다(UBossAttackAbility::StartPatternMovement).
	const FVector Away = (Boss->GetActorLocation() - AI->TargetActor->GetActorLocation()).GetSafeNormal2D();
	if (!Away.IsNearlyZero()) { MovementDirection = Boss->GetActorRotation().UnrotateVector(Away); }
}

void UStalkerRetreatFireAbility::HandleBossEvent(const FGameplayEventData& EventData)
{
	Super::HandleBossEvent(EventData);
	if (EventData.EventTag == BossGameplayTags::Event_Movement_Begin) { bMoving = true; }
}
