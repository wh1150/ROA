#include "Boss/Stalker/TerStalkerLegSweepAbility.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Boss/TerBossAIController.h"
#include "Boss/TerBossAnimNotifyState.h"
#include "Boss/TerBossBaseCharacter.h"
#include "Boss/TerBossGameplayTags.h"
#include "Components/SkeletalMeshComponent.h"
#include "Boss/TerBossMovementSafety.h"
#include "GameFramework/CharacterMovementComponent.h"

void UStalkerLegSweepAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	// 쓸기가 끝날 무렵 타겟이 몸 오른쪽에 있을 것 같으면 오른쪽으로 쓰는 반전판을 쓴다.
	bMirror = false;
	bWasTracking = false;
	AlignPastCommitLeft = 0.0f;
	HoldLoop.Reset();
	bHoldLoopStarted = false;
	const AActor* Boss = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	const APawn* BossPawn = Cast<APawn>(Boss);
	const ABossAIController* AI = BossPawn ? Cast<ABossAIController>(BossPawn->GetController()) : nullptr;
	if (MirrorMontage && AI && IsValid(AI->TargetActor))
	{
		const FVector Predicted = AI->TargetActor->GetActorLocation() + AI->TargetActor->GetVelocity() * SidePredictTime;
		bMirror = FVector::DotProduct(Predicted - Boss->GetActorLocation(), Boss->GetActorRightVector()) > 0.0;
	}
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
}

UAnimMontage* UStalkerLegSweepAbility::SelectAttackMontage(float TargetAngle) const
{
	return bMirror && MirrorMontage ? MirrorMontage.Get() : Super::SelectAttackMontage(TargetAngle);
}

void UStalkerLegSweepAbility::UpdateWindupApproach(float DeltaSeconds)
{
	Super::UpdateWindupApproach(DeltaSeconds);
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	// 버둥 섹션 반복: 본 공격 몽타주가 재생되면 한 번 걸고, 이후 매 프레임 되감김을 센다.
	if (UAnimInstance* Anim = IsActive() && Boss ? Boss->GetMesh()->GetAnimInstance() : nullptr)
	{
		const UAnimMontage* Current = Anim->GetCurrentActiveMontage();
		if (!bHoldLoopStarted && Current && Current == SelectAttackMontage(0.0f))
		{
			bHoldLoopStarted = true;
			HoldLoop.Begin(Anim, Current, HoldLoopSection, HoldLoopCount);
		}
		HoldLoop.Update();
	}
	const ABossAIController* AI = Boss ? Cast<ABossAIController>(Boss->GetController()) : nullptr;
	// 추적 구간은 Commit에서 끝난다. 그 뒤로는 AlignPastCommitTime 동안만 걷기를 이어 가고(회전은 끝남) 서서 찍는다.
	const bool bTracking = Boss && Boss->IsTrackingAttackTarget();
	if (bWasTracking && !bTracking) { AlignPastCommitLeft = AlignPastCommitTime; }
	bWasTracking = bTracking;
	const bool bPastCommit = !bTracking && AlignPastCommitLeft > 0.0f;
	if (bPastCommit) { AlignPastCommitLeft = FMath::Max(0.0f, AlignPastCommitLeft - DeltaSeconds); }
	const bool bWindow = AlignSpeed > 0.0f && IsActive() && AI && IsValid(AI->TargetActor)
		&& (bTracking || bPastCommit) && !Boss->IsDead() && !Boss->IsStaggered();
	if (!bWindow)
	{
		if (bAligning && Boss) { Boss->GetCharacterMovement()->StopMovementImmediately(); }
		bAligning = false;
		RestoreMaxWalkSpeed(Boss);
		return;
	}
	if (bAlignRaisesMaxWalkSpeed && SavedMaxWalkSpeed < 0.0f && AlignSpeed > Boss->GetCharacterMovement()->MaxWalkSpeed)
	{
		SavedMaxWalkSpeed = Boss->GetCharacterMovement()->MaxWalkSpeed;
		Boss->GetCharacterMovement()->MaxWalkSpeed = AlignSpeed;
	}
	const FVector Location = Boss->GetActorLocation();
	FVector Delta = AI->TargetActor->GetActorLocation()
		- Boss->GetActorForwardVector() * StrikePoint.X - Boss->GetActorRightVector() * (bMirror ? -StrikePoint.Y : StrikePoint.Y) - Location;
	Delta.Z = 0.0f;
	const float Distance = static_cast<float>(Delta.Size());
	if (Distance <= AlignTolerance) { return; }
	const FVector Direction = Delta / Distance;
	if (!BossMovementSafety::GroundPath(Boss, Location, Location + Direction * FMath::Min(Distance, 200.0f))) { return; }
	// 패턴 중에는 몸 회전이 꺼져 있어 입력 방향 그대로 옆/뒤로도 걷는다. 남은 거리를 확정까지 남은 시간에 나눠
	// 걸으므로 멀면 빠르고 가까우면 느리다. 추적 구간을 못 찾으면 예전처럼 가까워질 때만 느려진다.
	const float TimeToCommit = bPastCommit ? AlignPastCommitLeft : GetTimeToCommit(Boss);
	const float WantedSpeed = TimeToCommit > 0.0f ? Distance / FMath::Max(TimeToCommit, 0.1f) : Distance * 3.0f;
	const float MaxSpeed = FMath::Max(1.0f, Boss->GetCharacterMovement()->GetMaxSpeed());
	Boss->AddMovementInput(Direction, FMath::Min(1.0f, FMath::Min(AlignSpeed, WantedSpeed) / MaxSpeed));
	bAligning = true;
}

float UStalkerLegSweepAbility::GetTimeToCommit(const ABossBaseCharacter* Boss) const
{
	const UAnimInstance* Anim = Boss && Boss->GetMesh() ? Boss->GetMesh()->GetAnimInstance() : nullptr;
	const UAnimMontage* Montage = Anim ? Anim->GetCurrentActiveMontage() : nullptr;
	if (!Montage) { return -1.0f; }
	const float Position = Anim->Montage_GetPosition(Montage);
	for (const FAnimNotifyEvent& Event : Montage->Notifies)
	{
		const UBossAnimNotifyState* Window = Cast<UBossAnimNotifyState>(Event.NotifyStateClass);
		if (Window && Window->EndEventTag == BossGameplayTags::Event_Commit
			&& Position >= Event.GetTriggerTime() - UE_KINDA_SMALL_NUMBER && Position < Event.GetEndTriggerTime())
		{
			return Event.GetEndTriggerTime() - Position;
		}
	}
	return -1.0f;
}

void UStalkerLegSweepAbility::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	bAligning = false;
	HoldLoop.Reset();
	RestoreMaxWalkSpeed(Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()));
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UStalkerLegSweepAbility::RestoreMaxWalkSpeed(ABossBaseCharacter* Boss)
{
	if (SavedMaxWalkSpeed >= 0.0f && Boss) { Boss->GetCharacterMovement()->MaxWalkSpeed = SavedMaxWalkSpeed; }
	SavedMaxWalkSpeed = -1.0f;
}
