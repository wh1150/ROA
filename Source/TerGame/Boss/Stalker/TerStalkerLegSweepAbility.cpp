#include "Boss/Stalker/TerStalkerLegSweepAbility.h"

#include "Animation/AnimMontage.h"
#include "Boss/TerBossAIController.h"
#include "Boss/TerBossBaseCharacter.h"
#include "Boss/TerBossMovementSafety.h"
#include "GameFramework/CharacterMovementComponent.h"

void UStalkerLegSweepAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	// 쓸기가 끝날 무렵 타겟이 몸 오른쪽에 있을 것 같으면 오른쪽으로 쓰는 반전판을 쓴다.
	bMirror = false;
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
	const ABossAIController* AI = Boss ? Cast<ABossAIController>(Boss->GetController()) : nullptr;
	// 추적 구간은 Commit에서 끝난다. 그 뒤로는 서서 찍는다.
	const bool bWindow = AlignSpeed > 0.0f && IsActive() && AI && IsValid(AI->TargetActor)
		&& Boss->IsTrackingAttackTarget() && !Boss->IsDead() && !Boss->IsStaggered();
	if (!bWindow)
	{
		if (bAligning && Boss) { Boss->GetCharacterMovement()->StopMovementImmediately(); }
		bAligning = false;
		return;
	}
	const FVector Location = Boss->GetActorLocation();
	FVector Delta = AI->TargetActor->GetActorLocation()
		- Boss->GetActorForwardVector() * StrikePoint.X - Boss->GetActorRightVector() * (bMirror ? -StrikePoint.Y : StrikePoint.Y) - Location;
	Delta.Z = 0.0f;
	const float Distance = static_cast<float>(Delta.Size());
	if (Distance <= AlignTolerance) { return; }
	const FVector Direction = Delta / Distance;
	if (!BossMovementSafety::GroundPath(Boss, Location, Location + Direction * FMath::Min(Distance, 200.0f))) { return; }
	// 패턴 중에는 몸 회전이 꺼져 있어 입력 방향 그대로 옆/뒤로도 걷는다. 가까워지면 느려져 지나치지 않는다.
	const float MaxSpeed = FMath::Max(1.0f, Boss->GetCharacterMovement()->GetMaxSpeed());
	Boss->AddMovementInput(Direction, FMath::Min(1.0f, FMath::Min(AlignSpeed, Distance * 3.0f) / MaxSpeed));
	bAligning = true;
}

void UStalkerLegSweepAbility::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	bAligning = false;
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
