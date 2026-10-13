#include "Boss/Ability/TerBossAttackAbility.h"

#include "Boss/TerBossBaseCharacter.h"
#include "Boss/TerBossAIController.h"
#include "Boss/TerBossGameplayTags.h"
#include "Boss/TerBossPatternData.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "Abilities/Tasks/AbilityTask_ApplyRootMotionConstantForce.h"
#include "Abilities/Tasks/AbilityTask_ApplyRootMotionJumpForce.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "TimerManager.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "AI/Combat/TerAIAttackTraceComponent.h"

UBossAttackAbility::UBossAttackAbility()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
	ActivationOwnedTags.AddTag(BossGameplayTags::State_Attacking);
	ActivationBlockedTags.AddTag(BossGameplayTags::State_Staggered);
	ActivationBlockedTags.AddTag(BossGameplayTags::State_Dead);
}

void UBossAttackAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	if (!IsActive() || bEndingAttack)
	{
		return;
	}
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(ActorInfo->AvatarActor.Get());
	if (!Boss || !AttackMontage)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	// GAS의 Commit은 비용/쿨다운 확정이다. 애니메이션 방향 확정 Notify와 별개다.
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	bGuardableWindowOpen = false;
	bWindupApproachFinished = false;
	WindupApproachTravelled = 0.0f;
	LastWindupApproachLocation = Boss->GetActorLocation();

	UCharacterMovementComponent* Movement = Boss->GetCharacterMovement();
	bPreviousOrientRotationToMovement = Movement->bOrientRotationToMovement;
	bPreviousUseControllerDesiredRotation = Movement->bUseControllerDesiredRotation;
	bPreviousUseControllerRotationYaw = Boss->bUseControllerRotationYaw;
	bMovementPolicySaved = true;
	Movement->bOrientRotationToMovement = false;
	Movement->bUseControllerDesiredRotation = false;
	Boss->bUseControllerRotationYaw = false;
	if (ABossAIController* AI = Cast<ABossAIController>(Boss->GetController())) { AI->StopMovement(); }
	Movement->StopMovementImmediately();
	Boss->ConfigureAttackTracking(TrackingTurnSpeed, TrackingMaxAngle);

	UAbilityTask_WaitGameplayEvent* EventTask = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(
		this, FGameplayTag::RequestGameplayTag(TEXT("Boss.Event")), nullptr, false, false);
	EventTask->EventReceived.AddDynamic(this, &ThisClass::OnGameplayEvent);
	EventTask->ReadyForActivation();
	UAbilityTask_WaitGameplayEvent* CombatEventTask = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(
		this, FGameplayTag::RequestGameplayTag(TEXT("Ter.Combat.Event")), nullptr, false, false);
	CombatEventTask->EventReceived.AddDynamic(this, &ThisClass::OnGameplayEvent);
	CombatEventTask->ReadyForActivation();
	ABossAIController* AI = Cast<ABossAIController>(Boss->GetController());
	const FGameplayAbilitySpec* Spec = GetCurrentAbilitySpec();
	const UBossPatternData* Pattern = Spec ? Cast<UBossPatternData>(Spec->SourceObject.Get()) : nullptr;
	if (Pattern && Pattern->Purpose == EBossPatternPurpose::Reposition && RepositionMoveDistance > 0.0f)
	{
		bLeapMontage = true;
		PrepareLeapParams = BossPrepareMovement::FromDistance(RepositionMove, RepositionMoveDistance);
		PrepareDirection = Boss->GetActorForwardVector().GetSafeNormal2D()
			* (BossPrepareMovement::IsBackward(RepositionMove) ? -1.0f : 1.0f);
		PlayPatternMontage(AttackMontage, false);
		return;
	}
	const FVector Offset = AI && IsValid(AI->TargetActor)
		? AI->TargetActor->GetActorLocation() - Boss->GetActorLocation() : FVector::ZeroVector;
	if (const FBossPrepareOption* Option = AI && IsValid(AI->TargetActor) ? FindPrepareOption(Offset.Size2D()) : nullptr)
	{
		// 방향 정렬을 기다리지 않고 출발한다. 웅크림~체공 동안 타겟 쪽으로 돌고, 도약 방향은 이륙 때 다시 맞춘다.
		bLeapMontage = true;
		bPrepareToTarget = true;
		PrepareMove = Option->Move;
		PrepareTargetDistance = Option->TargetDistance;
		PrepareLeapParams = BossPrepareMovement::ToTarget(Option->Move, Offset.Size2D(), Option->TargetDistance);
		PrepareDirection = Offset.GetSafeNormal2D();
		if (PrepareDirection.IsNearlyZero()) { PrepareDirection = Boss->GetActorForwardVector().GetSafeNormal2D(); }
		if (BossPrepareMovement::IsBackward(Option->Move)) { PrepareDirection *= -1.0f; }
		PlayPatternMontage(Option->Montage, true);
		Boss->ConfigureAttackTracking(PrepareTurnSpeed, 180.0f);
		Boss->SetAttackTracking(true);
		return;
	}
	if (AI && IsValid(AI->TargetActor)
		&& CanPrepareAtDistance(FVector::Dist2D(Boss->GetActorLocation(), AI->TargetActor->GetActorLocation())))
	{
		PlayPatternMontage(PreparationMontage, true);
	}
	else { StartAttackMontage(); }
}

bool UBossAttackAbility::CanPrepareAtDistance(float Distance) const
{
	return FindPrepareOption(Distance) || (PreparationMontage && Distance <= PreparationMaxTargetDistance);
}

bool UBossAttackAbility::CanWindupApproachAtDistance(const UBossPatternData* Pattern, float Distance) const
{
	if (!Pattern || Pattern->Purpose != EBossPatternPurpose::Attack || WindupApproachSpeed <= 0.0f
		|| WindupApproachMaxDistance <= 0.0f || !AttackMontage || !AttackMontage->HasRootMotion()) { return false; }
	return Distance > WindupApproachStopDistance
		&& Pattern->IsInExecutionRange(FMath::Max(WindupApproachStopDistance, Distance - WindupApproachMaxDistance));
}

void UBossAttackAbility::UpdateWindupApproach(float DeltaSeconds)
{
	// 최대 이동 0은 접근을 쓰지 않는 것으로 본다(선택 판정과 동일). 속도만 남아 루트 모션이 멈추지 않게 한다.
	if (!IsActive() || WindupApproachSpeed <= 0.0f || WindupApproachMaxDistance <= 0.0f || bPlayingPreparation || bLeapMontage
		|| bWindupApproachFinished) { return; }
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	ABossAIController* AI = Boss ? Cast<ABossAIController>(Boss->GetController()) : nullptr;
	UAnimInstance* Anim = Boss ? Boss->GetMesh()->GetAnimInstance() : nullptr;
	if (!Boss || !Anim || !PlayingMontage || !PlayingMontage->HasRootMotion()) { return; }
	if (!bWindupRootScaleSaved)
	{
		PreviousWindupRootScale = Boss->GetAnimRootMotionTranslationScale();
		bWindupRootScaleSaved = true;
		LastWindupApproachLocation = Boss->GetActorLocation();
	}
	WindupApproachTravelled += FVector::Dist2D(LastWindupApproachLocation, Boss->GetActorLocation());
	LastWindupApproachLocation = Boss->GetActorLocation();
	float Scale = 0.0f;
	if (AI && IsValid(AI->TargetActor) && Boss->IsTrackingAttackTarget()
		&& AttackPhase == EBossAttackPhase::Windup && !Boss->IsDead() && !Boss->IsStaggered() && DeltaSeconds > 0.0f)
	{
		const FVector Offset = AI->TargetActor->GetActorLocation() - Boss->GetActorLocation();
		const float Position = Anim->Montage_GetPosition(PlayingMontage);
		const float End = FMath::Min(PlayingMontage->GetPlayLength(), Position + DeltaSeconds * FMath::Max(0.0f, Anim->Montage_GetPlayRate(PlayingMontage)));
		const float RootDistance = PlayingMontage->ExtractRootMotionFromTrackRange(Position, End, FAnimExtractContext(Position, true)).GetTranslation().Size2D();
		const float AllowedDistance = FMath::Min3(WindupApproachSpeed * DeltaSeconds,
			FMath::Max(0.0f, static_cast<float>(Offset.Size2D()) - WindupApproachStopDistance),
			FMath::Max(0.0f, WindupApproachMaxDistance - WindupApproachTravelled));
		// 먼저 몸을 돌린다. 옆/뒤 타겟을 향해 전진하거나 Root Motion을 확대하지 않는다.
		const float Facing = FMath::Max(0.0f, FVector::DotProduct(Boss->GetActorForwardVector(), Offset.GetSafeNormal2D()));
		if (RootDistance > UE_SMALL_NUMBER) { Scale = FMath::Min(PreviousWindupRootScale, AllowedDistance * Facing / RootDistance); }
	}
	Boss->SetAnimRootMotionTranslationScale(Scale);
}

void UBossAttackAbility::StopWindupApproach()
{
	bWindupApproachFinished = true;
	if (bWindupRootScaleSaved)
	{
		if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()))
		{
			Boss->SetAnimRootMotionTranslationScale(PreviousWindupRootScale);
		}
		bWindupRootScaleSaved = false;
	}
}

const FBossPrepareOption* UBossAttackAbility::FindPrepareOption(float Distance) const
{
	for (const FBossPrepareOption& Option : PrepareOptions)
	{
		const float MoveDistance = BossPrepareMovement::IsBackward(Option.Move)
			? Option.TargetDistance - Distance : Distance - Option.TargetDistance;
		if (Option.Montage && !Option.Montage->HasRootMotion() && MoveDistance > 0.0f
			&& Distance >= Option.MinTargetDistance && Distance <= Option.MaxTargetDistance)
		{
			return &Option;
		}
	}
	return nullptr;
}

void UBossAttackAbility::StartPrepareLeap()
{
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	if (!Boss || !bLeapMontage || bLeapStarted || !PlayingMontage || PlayingMontage->HasRootMotion()) { return; }
	bLeapStarted = true;
	const ABossAIController* AI = Cast<ABossAIController>(Boss->GetController());
	if (bPrepareToTarget && AI && IsValid(AI->TargetActor))
	{
		// 웅크리는 동안 타겟이 움직였으면 이륙 순간의 위치로 방향과 거리를 맞춘다. 몸은 체공 중에도 계속 타겟을 향해 돈다.
		const FVector Offset = AI->TargetActor->GetActorLocation() - Boss->GetActorLocation();
		if (!Offset.GetSafeNormal2D().IsNearlyZero())
		{
			PrepareLeapParams = BossPrepareMovement::ToTarget(PrepareMove, Offset.Size2D(), PrepareTargetDistance);
			PrepareDirection = Offset.GetSafeNormal2D() * (BossPrepareMovement::IsBackward(PrepareMove) ? -1.0f : 1.0f);
		}
	}
	else { Boss->SetAttackTracking(false); }
	PrepareJumpTask = UAbilityTask_ApplyRootMotionJumpForce::ApplyRootMotionJumpForce(this, TEXT("BossPrepareLeap"),
		PrepareDirection.Rotation(), PrepareLeapParams.Distance, PrepareLeapParams.Height, PrepareLeapParams.Duration,
		0.8f, true, ERootMotionFinishVelocityMode::SetVelocity, FVector::ZeroVector, 0.0f, nullptr, nullptr);
	PrepareJumpTask->OnFinish.AddDynamic(this, &ThisClass::OnPrepareLeapFinished);
	PrepareJumpTask->ReadyForActivation();
	if (UAnimInstance* Anim = Boss->GetMesh()->GetAnimInstance())
	{
		Anim->Montage_SetPlayRate(PlayingMontage, PrepareLeapParams.AnimAirSpan / PrepareLeapParams.Duration);
	}
	// 착지 없이 낙하하는 경우에도 Task와 공격 예약을 무기한 유지하지 않는다.
	GetWorld()->GetTimerManager().SetTimer(PrepareLeapTimeout, this, &ThisClass::OnPrepareLeapTimeout, PrepareLeapParams.Duration + 1.0f, false);
}

void UBossAttackAbility::StopPrepareLeap()
{
	GetWorld()->GetTimerManager().ClearTimer(PrepareLeapTimeout);
	if (PrepareJumpTask)
	{
		PrepareJumpTask->EndTask();
		PrepareJumpTask = nullptr;
	}
	if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()))
	{
		if (UAnimInstance* Anim = Boss->GetMesh()->GetAnimInstance()) { Anim->Montage_SetPlayRate(PlayingMontage, 1.0f); }
	}
}

void UBossAttackAbility::OnPrepareLeapFinished()
{
	if (!IsActive() || !bLeapMontage) { return; }
	StopPrepareLeap();
	if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()))
	{
		Boss->GetCharacterMovement()->StopMovementImmediately();
		if (UAnimInstance* Anim = Boss->GetMesh()->GetAnimInstance())
		{
			const FName Section = Anim->Montage_GetCurrentSection(PlayingMontage);
			if (Section == TEXT("Air") || Section == TEXT("Default")) { Anim->Montage_JumpToSection(TEXT("Land"), PlayingMontage); }
		}
	}
}

void UBossAttackAbility::OnPrepareLeapTimeout()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}

void UBossAttackAbility::PlayPatternMontage(UAnimMontage* Montage, bool bPreparation)
{
	bPlayingPreparation = bPreparation;
	PlayingMontage = Montage;
	AttackPhase = bPreparation ? EBossAttackPhase::Preparation : EBossAttackPhase::Windup;
	bDirectionCommitted = false;
	// WindupWindows는 첫 타부터 Notify가 추적을 소유한다. 원본 루트 이동/회전은 보존한다.
	if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()))
	{
		Boss->SetAttackTracking(RequiresAttackPreAlignment() && CanTrackAttackTarget());
	}

	UAbilityTask_PlayMontageAndWait* MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this, NAME_None, Montage);
	if (bPreparation) { MontageTask->OnCompleted.AddDynamic(this, &ThisClass::OnPreparationCompleted); }
	else { MontageTask->OnCompleted.AddDynamic(this, &ThisClass::OnMontageCompleted); }
	MontageTask->OnInterrupted.AddDynamic(this, &ThisClass::OnMontageCancelled);
	MontageTask->OnCancelled.AddDynamic(this, &ThisClass::OnMontageCancelled);
	MontageTask->ReadyForActivation();
}

UAnimMontage* UBossAttackAbility::SelectAttackMontage(float TargetAngle) const
{
	return AttackMontage;
}

void UBossAttackAbility::StartAttackMontage()
{
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	ABossAIController* AI = Boss ? Cast<ABossAIController>(Boss->GetController()) : nullptr;
	const FGameplayAbilitySpec* Spec = GetCurrentAbilitySpec();
	const UBossPatternData* Pattern = Spec ? Cast<UBossPatternData>(Spec->SourceObject.Get()) : nullptr;
	const FVector Offset = AI && IsValid(AI->TargetActor) ? AI->TargetActor->GetActorLocation() - Boss->GetActorLocation() : FVector::ZeroVector;
	const float Angle = Boss ? FMath::FindDeltaAngleDegrees(Boss->GetActorRotation().Yaw, Offset.Rotation().Yaw) : 0.0f;
	if (!Boss || Boss->IsDead() || Boss->IsStaggered()
		|| (AI && !IsValid(AI->TargetActor))
		|| (Pattern && AI && ((!Pattern->IsInExecutionRange(Offset.Size2D()) && !CanWindupApproachAtDistance(Pattern, Offset.Size2D()))
			|| (Pattern->Purpose == EBossPatternPurpose::Attack && RequiresAttackPreAlignment() && FMath::Abs(Angle)
				> (Pattern->StartFacingTolerance >= 0.0f ? Pattern->StartFacingTolerance : AI->AttackFacingTolerance)))))
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}
	Boss->AttackTrace->OnTraceHit.AddUniqueDynamic(this, &ThisClass::HandleAttackTraceHit);
	Boss->AttackTrace->OnTraceWindowChanged.AddUniqueDynamic(this, &ThisClass::HandleAttackTraceWindow);
	Boss->AttackTrace->BeginAttack();
	// 준비 도약용 회전 설정을 본 공격의 추적 값으로 되돌린다.
	Boss->ConfigureAttackTracking(TrackingTurnSpeed, TrackingMaxAngle);
	PlayPatternMontage(SelectAttackMontage(Angle), false);
}

void UBossAttackAbility::HandleAttackTraceHit(const FHitResult& Hit, FName HitId, bool bCanBeGuarded)
{
	if (IsActive() && !bEndingAttack && AttackPhase != EBossAttackPhase::Recovery && Hit.GetActor())
	{
		OnAttackTraceHit(Hit, HitId, bCanBeGuarded);
		// BP may cancel the attack while resolving contact.
		if (!IsActive() || bEndingAttack) { return; }
		const FGameplayAbilitySpec* Spec = GetCurrentAbilitySpec();
		const UBossPatternData* Pattern = Spec ? Cast<UBossPatternData>(Spec->SourceObject.Get()) : nullptr;
		if (Pattern)
		{
			ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
			FTerCombatHitDispatchParams Params;
			Params.SourceAbilitySystem = GetAbilitySystemComponentFromActorInfo();
			Params.Target = Hit.GetActor();
			Params.HitResult = Hit;
			Params.HitId = HitId;
			Params.AttackDirection = Boss ? Hit.GetActor()->GetActorLocation() - Boss->GetActorLocation() : FVector::ZeroVector;
			Params.bCanBeGuarded = bCanBeGuarded;
			Params.FixedDamage = Pattern->Damage;
			Params.PoiseDamage = Pattern->PoiseDamage;
			FTerCombatHitDispatcher::Dispatch(Params);
		}
	}
}

void UBossAttackAbility::HandleAttackTraceWindow(bool bActive)
{
	if (IsActive() && !bEndingAttack && AttackPhase != EBossAttackPhase::Recovery)
	{
		LockAttackDirection();
		AttackPhase = bActive ? EBossAttackPhase::Active : EBossAttackPhase::FollowThrough;
		// 다음 타의 명시적 선딜만 새 조준을 열 수 있다. 특수 이동은 파생 클래스에서도 잠근다.
		bDirectionCommitted = bActive;
		const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
		bGuardableWindowOpen = bActive && Boss && Boss->AttackTrace->IsCurrentTraceGuardable();
	}
}

void UBossAttackAbility::LockAttackDirection()
{
	StopWindupApproach();
	bDirectionCommitted = true;
	if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()))
	{
		Boss->SetAttackTracking(false);
	}
}

bool UBossAttackAbility::CanTrackAttackTarget() const
{
	const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	return bTrackDuringWindup && !bPlayingPreparation && !bLeapMontage && !bDirectionCommitted
		&& PlayingMontage && Boss && !Boss->IsDead() && !Boss->IsStaggered() && !Boss->AttackTrace->IsTracing()
		&& (AttackPhase == EBossAttackPhase::Windup || AttackPhase == EBossAttackPhase::FollowThrough)
		&& (FacingPolicy == EBossAttackFacingPolicy::WindupWindows || !PlayingMontage->HasRootMotion());
}

void UBossAttackAbility::OnPreparationCompleted()
{
	const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	if (bLeapMontage && (!bLeapStarted || !Boss || Boss->GetCharacterMovement()->IsFalling()))
	{
		OnMontageCancelled();
		return;
	}
	StopPrepareLeap();
	bLeapMontage = false;
	bLeapStarted = false;
	bPrepareToTarget = false;
	StopPatternMovement();
	if (IsActive()) { StartAttackMontage(); }
}

void UBossAttackAbility::StartPatternMovement()
{
	StopPatternMovement();
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	const float Speed = bPlayingPreparation ? PreparationMovementSpeed : MovementSpeed;
	const FVector LocalDirection = bPlayingPreparation ? PreparationMovementDirection : MovementDirection;
	// 루트 이동이 있는 클립과 수치 이동을 겹치지 않는다. 이동 방향은 구간 시작 때 확정한다.
	if (!Boss || bLeapMontage || Speed <= 0.0f || !PlayingMontage || PlayingMontage->HasRootMotion() || AttackPhase == EBossAttackPhase::Recovery) { return; }
	const FVector Direction = Boss->GetActorRotation().RotateVector(LocalDirection).GetSafeNormal2D();
	if (Direction.IsNearlyZero()) { return; }
	MovementTask = UAbilityTask_ApplyRootMotionConstantForce::ApplyRootMotionConstantForce(this, TEXT("BossPatternMovement"),
		Direction, Speed, -1.0f, false, nullptr, ERootMotionFinishVelocityMode::SetVelocity, FVector::ZeroVector, 0.0f, true);
	MovementTask->ReadyForActivation();
}

void UBossAttackAbility::StopPatternMovement()
{
	if (MovementTask)
	{
		MovementTask->EndTask();
		MovementTask = nullptr;
		if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()))
		{
			Boss->GetCharacterMovement()->StopMovementImmediately();
		}
	}
}

void UBossAttackAbility::OnGameplayEvent(FGameplayEventData EventData)
{
	if (!IsActive() || bEndingAttack) { return; }
	if (bLeapMontage && EventData.EventTag == BossGameplayTags::Event_Prepare_LiftOff) { StartPrepareLeap(); }
	if (bLeapMontage && EventData.EventTag == BossGameplayTags::Event_Prepare_Land)
	{
		if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()))
		{
			if (UAnimInstance* Anim = Boss->GetMesh()->GetAnimInstance()) { Anim->Montage_SetPlayRate(PlayingMontage, 1.0f); }
		}
	}
	if (EventData.EventTag == BossGameplayTags::Event_Commit || EventData.EventTag == BossGameplayTags::Event_Tracking_End
		|| EventData.EventTag == BossGameplayTags::Event_Recovery)
	{
		LockAttackDirection();
	}
	else if (EventData.EventTag == BossGameplayTags::Event_Tracking_Begin && CanTrackAttackTarget())
	{
		AttackPhase = EBossAttackPhase::Windup;
		if (bWindupApproachEveryWindow && bWindupApproachFinished)
		{
			bWindupApproachFinished = false;
			WindupApproachTravelled = 0.0f;
		}
		if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo())) { Boss->SetAttackTracking(true); }
	}
	if (EventData.EventTag == BossGameplayTags::Event_Movement_Begin) { StartPatternMovement(); }
	if (EventData.EventTag == BossGameplayTags::Event_Movement_End) { StopPatternMovement(); }
	if (EventData.EventTag == BossGameplayTags::Event_AttackWindow_Begin && !bPlayingPreparation
		&& AttackPhase != EBossAttackPhase::Recovery)
	{
		LockAttackDirection();
		AttackPhase = EBossAttackPhase::Active;
	}
	if (EventData.EventTag == BossGameplayTags::Event_AttackWindow_End && !bPlayingPreparation
		&& AttackPhase != EBossAttackPhase::Recovery)
	{
		LockAttackDirection();
		if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()); Boss && !Boss->AttackTrace->IsTracing())
		{
			AttackPhase = EBossAttackPhase::FollowThrough;
			bDirectionCommitted = false;
		}
	}
	if (EventData.EventTag == BossGameplayTags::Event_Recovery)
	{
		AttackPhase = EBossAttackPhase::Recovery;
		bGuardableWindowOpen = false;
		if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo())) { Boss->AttackTrace->EndAttack(); }
		StopPatternMovement();
	}
	HandleBossEvent(EventData);
	OnAttackEvent(EventData);
}

void UBossAttackAbility::OnMontageCompleted()
{
	const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	if (bLeapMontage && (!bLeapStarted || !Boss || Boss->GetCharacterMovement()->IsFalling()))
	{
		OnMontageCancelled();
		return;
	}
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UBossAttackAbility::OnMontageCancelled()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}

void UBossAttackAbility::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (!IsActive() || bEndingAttack)
	{
		return;
	}
	bEndingAttack = true;
	StopWindupApproach();
	StopPrepareLeap();
	bLeapMontage = false;
	bLeapStarted = false;
	bPrepareToTarget = false;
	StopPatternMovement();
	PlayingMontage = nullptr;
	bDirectionCommitted = false;
	AttackPhase = EBossAttackPhase::Inactive;
	bGuardableWindowOpen = false;
	if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()))
	{
		Boss->AttackTrace->OnTraceHit.RemoveDynamic(this, &ThisClass::HandleAttackTraceHit);
		Boss->AttackTrace->OnTraceWindowChanged.RemoveDynamic(this, &ThisClass::HandleAttackTraceWindow);
		Boss->AttackTrace->EndAttack();
		Boss->SetAttackTracking(false);
		if (bMovementPolicySaved)
		{
			Boss->GetCharacterMovement()->bOrientRotationToMovement = bPreviousOrientRotationToMovement;
			Boss->GetCharacterMovement()->bUseControllerDesiredRotation = bPreviousUseControllerDesiredRotation;
			Boss->bUseControllerRotationYaw = bPreviousUseControllerRotationYaw;
		}
	}
	bMovementPolicySaved = false;
	OnAttackFinished(bWasCancelled);
	// Super가 Ability Task와 Montage를 정리하고 ActivationOwnedTags를 해제한다.
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
	bEndingAttack = false;
}
