#include "Boss/Ability/TerBossJumpAttackAbility.h"

#include "Boss/TerBossAIController.h"
#include "Engine/World.h"
#include "Boss/TerBossBaseCharacter.h"
#include "Boss/TerBossGameplayTags.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "MotionWarpingComponent.h"
#include "TimerManager.h"

FVector UBossJumpAttackAbility::ComputeLandingLocation(const FVector& BossLocation, const FVector& TargetLocation, float Offset)
{
	// 보스와 타겟 사이 수평 거리 구하고 Offset 이하면 보스 현재 위치 그대로 반환.
	const FVector Delta = TargetLocation - BossLocation;
	const float Distance = Delta.Size2D();
	if (Distance <= Offset)
	{
		return BossLocation;
	}
	
	// Offset 보다 멀면 타겟보다 Offset 만큼 앞 지점 반환(착지 시 공격 모션에서 내리치는 주먹 위치가 플레이어와 맞게 하기 위함)
	const FVector Landing = TargetLocation - Delta.GetSafeNormal2D() * Offset;
	return FVector(Landing.X, Landing.Y, BossLocation.Z);
}

void UBossJumpAttackAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	if (!IsActive())
	{
		return;
	}
	// Commit 전까지 타겟을 따라 착지 지점을 갱신한다. Warp 구간은 매 Root Motion 갱신 때 이 값을 읽는다.
	UpdateWarpTarget();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(TrackTimer, this, &ThisClass::UpdateWarpTarget, 1.0f / 30.0f, true);
	}
}

void UBossJumpAttackAbility::HandleBossEvent(const FGameplayEventData& EventData)
{
	// 도약 시작
	if (EventData.EventTag == BossGameplayTags::Event_Commit)
	{
		if (AttackPhase != EBossAttackPhase::Preparation && AttackPhase != EBossAttackPhase::Recovery) { LockLandingTarget(); }
	}
	// 이동 모드를 Flying으로 전환(Walking 모드는 Root Motion의 위아래 이동을 버려서 점프가 안됨)
	else if (EventData.EventTag == BossGameplayTags::Event_Flight_Begin
		&& AttackPhase != EBossAttackPhase::Preparation && AttackPhase != EBossAttackPhase::Recovery)
	{
		// Commit이 늦거나 누락되어도 이륙 시 착지 목표를 한 번만 확정한다.
		LockLandingTarget();
		SetAirborne(true);
	}
	// 이동 모드를 Falling으로 전환. CharacterMovement가 바닥을 찾아 바로 Walking이 된다.
	else if (EventData.EventTag == BossGameplayTags::Event_Flight_End)
	{
		SetAirborne(false);
	}
}

bool UBossJumpAttackAbility::CanTrackAttackTarget() const
{
	return !bLandingCommitted && Super::CanTrackAttackTarget();
}

void UBossJumpAttackAbility::LockLandingTarget()
{
	if (!bLandingCommitted)
	{
		UpdateWarpTarget();
		bLandingCommitted = true;
	}
	LockAttackDirection();
	if (UWorld* World = GetWorld()) { World->GetTimerManager().ClearTimer(TrackTimer); }
}

void UBossJumpAttackAbility::UpdateWarpTarget() const
{
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	const ABossAIController* AI = Boss ? Cast<ABossAIController>(Boss->GetController()) : nullptr;
	if (!Boss || !Boss->MotionWarping || !AI || !IsValid(AI->TargetActor))
	{
		// 타겟이 없으면 Warp Target을 두지 않는다. Montage에 구운 기본 거리로 이동한다.
		return;
	}
	if (bLandingCommitted) { return; }
	const FVector Landing = ComputeLandingLocation(Boss->GetActorLocation(), AI->TargetActor->GetActorLocation(), LandingOffset);
	
	// MotionWarping 컴포넌트에 WarpTargetName 라는 이름으로 목표 지점을 등록한다.
	Boss->MotionWarping->AddOrUpdateWarpTargetFromLocation(WarpTargetName, Landing);
}

void UBossJumpAttackAbility::SetAirborne(bool bInAirborne)
{
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	if (!Boss || bAirborne == bInAirborne)
	{
		return;
	}
	bAirborne = bInAirborne;
	// Walking은 Root Motion의 수직 이동을 버린다. 착지 후에는 Falling으로 바닥을 다시 찾는다.
	Boss->GetCharacterMovement()->SetMovementMode(bAirborne ? MOVE_Flying : MOVE_Falling);
}

void UBossJumpAttackAbility::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (IsActive())
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(TrackTimer);
		}
		// 공중에서 경직/사망으로 취소되어도 비행 상태로 남지 않게 한다.
		SetAirborne(false);
		if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()); Boss && Boss->MotionWarping)
		{
			Boss->MotionWarping->RemoveWarpTarget(WarpTargetName);
		}
	}
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
	bLandingCommitted = false;
}
