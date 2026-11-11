#include "Boss/Stalker/TerStalkerDoubleStabAbility.h"

#include "Boss/Animation/TerGaitStateComponent.h"
#include "Boss/Stalker/TerStalkerBossCharacter.h"
#include "Boss/TerBossAIController.h"
#include "Boss/TerBossGameplayTags.h"

bool UStalkerDoubleStabAbility::CanActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags,
	const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionallyRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionallyRelevantTags)) { return false; }
	// 패턴 선택기도 이 검사를 거치므로, 타겟이 뒤쪽이면 이 패턴은 후보에서 빠진다.
	const APawn* Boss = ActorInfo ? Cast<APawn>(ActorInfo->AvatarActor.Get()) : nullptr;
	const ABossAIController* AI = Boss ? Cast<ABossAIController>(Boss->GetController()) : nullptr;
	if (!AI || !IsValid(AI->TargetActor)) { return true; }
	const FVector Offset = AI->TargetActor->GetActorLocation() - Boss->GetActorLocation();
	return FMath::Abs(FMath::FindDeltaAngleDegrees(Boss->GetActorRotation().Yaw, Offset.Rotation().Yaw)) <= MaxStartAngle;
}

void UStalkerDoubleStabAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	StrikeIndex = 0;
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
}

int32 UStalkerDoubleStabAbility::ChooseLeg(const FVector& Goal) const
{
	// 앞다리 둘 중 디딘 발이 타겟에 가까운 쪽부터 찍는다.
	const AStalkerBossCharacter* Boss = Cast<AStalkerBossCharacter>(GetAvatarActorFromActorInfo());
	const UTerGaitStateComponent* Gait = Boss ? Boss->GetGaitState() : nullptr;
	const int32 Left = FindLeg(TEXT("foot_l")), Right = FindLeg(TEXT("foot_r"));
	FTerGaitLegState L, R;
	if (!Gait || !Gait->GetLegState(Left, L) || !Gait->GetLegState(Right, R)) { return INDEX_NONE; }
	return FVector::DistSquared2D(L.FootLocation, Goal) <= FVector::DistSquared2D(R.FootLocation, Goal) ? Left : Right;
}

void UStalkerDoubleStabAbility::HandleBossEvent(const FGameplayEventData& EventData)
{
	Super::HandleBossEvent(EventData);
	const AStalkerBossCharacter* Boss = Cast<AStalkerBossCharacter>(GetAvatarActorFromActorInfo());
	UTerGaitStateComponent* Gait = Boss ? Boss->GetGaitState() : nullptr;
	// 다음 다리가 꽂히는 순간, 앞서 찍고 그 자리에 남아 있던 다리를 몸 기준 제자리로 돌려보낸다(멀면 바닥을 끌며).
	if (EventData.EventTag == BossGameplayTags::Event_AttackWindow_Begin && StrikeIndex > 0 && Gait)
	{
		Gait->ReturnLegHome(PreviousLeg);
	}
	// 찍은 뒤에 오는 Tracking 창마다 반대쪽 앞다리로 바꿔 다시 추적한다.
	// 창 수를 세지 않는다: 몽타주 0초 근처의 첫 창 Begin은 오지 않을 수 있다(첫 추적은 활성화 때 시작한다).
	if (EventData.EventTag != BossGameplayTags::Event_Tracking_Begin || !bHit) { return; }
	FTerGaitLegState Leg;
	const bool bWasLeft = Gait && Gait->GetLegState(LegIndex, Leg) && Leg.FootBone == TEXT("foot_l");
	const int32 Previous = LegIndex;
	if (UseLeg(FindLeg(bWasLeft ? TEXT("foot_r") : TEXT("foot_l"))))
	{
		PreviousLeg = Previous;
		++StrikeIndex;
		bHit = false;
		StartTracking();
	}
}
