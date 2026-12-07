#include "Boss/Ability/StalkerPlantPullAbility.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Boss/TerBossAIController.h"
#include "Boss/TerBossAnimNotifyState.h"
#include "Boss/TerBossBaseCharacter.h"
#include "Boss/TerBossGameplayTags.h"
#include "Components/SkeletalMeshComponent.h"

UStalkerPlantPullAbility::UStalkerPlantPullAbility()
{
	AlignSpeed = 0.0f;
	bAllowAttackMove = false;
	WindupApproachMaxRootScale = 1.1f;
}

void UStalkerPlantPullAbility::UpdateWindupApproach(float DeltaSeconds)
{
	// 공용 선딜 접근은 Commit에서 배율을 원복한다. 이 패턴은 다음 추적 구간까지 배율을 유지한다.
	if (!IsActive() || AttackPhase != EBossAttackPhase::Windup || WindupApproachSpeed <= 0.0f
		|| WindupApproachMaxDistance <= 0.0f || DeltaSeconds <= 0.0f) { return; }
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	const ABossAIController* AI = Boss ? Cast<ABossAIController>(Boss->GetController()) : nullptr;
	UAnimInstance* Anim = Boss && Boss->GetMesh() ? Boss->GetMesh()->GetAnimInstance() : nullptr;
	UAnimMontage* Montage = Anim ? Anim->GetCurrentActiveMontage() : nullptr;
	if (!Boss || !Anim || !AI || !IsValid(AI->TargetActor) || !Boss->IsTrackingAttackTarget()
		|| Boss->IsDead() || Boss->IsStaggered() || Montage != AttackMontage || !Montage || !Montage->HasRootMotion()) { return; }
	// 공용 지형 안전 검사가 루트 이동을 막았을 때 다시 켜지 않는다.
	if (Boss->GetAnimRootMotionTranslationScale() <= UE_SMALL_NUMBER) { return; }
	const float Position = Anim->Montage_GetPosition(Montage);
	float CommitTime = -1.0f;
	for (const FAnimNotifyEvent& Event : Montage->Notifies)
	{
		const UBossAnimNotifyState* Window = Cast<UBossAnimNotifyState>(Event.NotifyStateClass);
		if (Window && Window->BeginEventTag == BossGameplayTags::Event_Tracking_Begin
			&& Window->EndEventTag == BossGameplayTags::Event_Commit
			&& Position >= Event.GetTriggerTime() - UE_KINDA_SMALL_NUMBER && Position < Event.GetEndTriggerTime())
		{
			CommitTime = Event.GetEndTriggerTime();
			break;
		}
	}
	if (CommitTime < 0.0f) { return; }
	float PullEnd = Montage->GetPlayLength();
	for (const FAnimNotifyEvent& Event : Montage->Notifies)
	{
		const UBossAnimNotifyState* Window = Cast<UBossAnimNotifyState>(Event.NotifyStateClass);
		if (Window && Window->BeginEventTag == BossGameplayTags::Event_Tracking_Begin
			&& Event.GetTriggerTime() > CommitTime)
		{
			PullEnd = FMath::Min(PullEnd, Event.GetTriggerTime());
		}
	}
	const float RootDistance = Boss->GetMesh()->GetComponentTransform().TransformVector(
		Montage->ExtractRootMotionFromTrackRange(CommitTime, PullEnd, FAnimExtractContext(CommitTime, true)).GetTranslation()).Size2D();
	if (RootDistance <= UE_SMALL_NUMBER) { return; }
	if (!bPullRootScaleSaved)
	{
		PreviousPullRootScale = Boss->GetAnimRootMotionTranslationScale();
		bPullRootScaleSaved = true;
	}
	const float Duration = (PullEnd - CommitTime) / FMath::Max(UE_SMALL_NUMBER, FMath::Abs(Anim->Montage_GetPlayRate(Montage)));
	const float Distance = FVector::Dist2D(Boss->GetActorLocation(), AI->TargetActor->GetActorLocation());
	const float AllowedDistance = FMath::Min3(WindupApproachSpeed * Duration, WindupApproachMaxDistance,
		FMath::Max(0.0f, Distance - WindupApproachStopDistance));
	const float Scale = FMath::Clamp(AllowedDistance / (RootDistance * PreviousPullRootScale),
		0.9f, FMath::Clamp(WindupApproachMaxRootScale, 0.9f, 1.1f));
	Boss->SetAnimRootMotionTranslationScale(PreviousPullRootScale * Scale);
}

void UStalkerPlantPullAbility::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	const bool bRestoreScale = bPullRootScaleSaved;
	const float RestoreScale = PreviousPullRootScale;
	bPullRootScaleSaved = false;
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
	// 공용 종료 처리의 지형 차단 해제 뒤에, 패턴 시작 전 배율로 돌린다.
	if (bRestoreScale && IsValid(Boss)) { Boss->SetAnimRootMotionTranslationScale(RestoreScale); }
}

