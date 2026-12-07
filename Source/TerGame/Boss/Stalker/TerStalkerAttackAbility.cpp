#include "Boss/Stalker/TerStalkerAttackAbility.h"

#include "Abilities/Tasks/AbilityTask_ApplyRootMotionConstantForce.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Boss/TerBossGameplayTags.h"
#include "Animation/AnimMontage.h"
#include "Boss/TerBossAIController.h"
#include "Boss/TerBossAnimNotifyState.h"
#include "Boss/TerBossBaseCharacter.h"
#include "Boss/TerBossMovementSafety.h"
#include "Boss/TerBossPatternData.h"
#include "Boss/Stalker/TerStalkerAIController.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "TimerManager.h"

void UStalkerAttackAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	if (!bResumingAttack && !RepositionOptions.IsEmpty())
	{
		SavedHandle = Handle;
		SavedActorInfo = ActorInfo;
		SavedActivationInfo = ActivationInfo;
		bHasSavedTrigger = TriggerEventData != nullptr;
		SavedTrigger = TriggerEventData ? *TriggerEventData : FGameplayEventData();
		if (TryStartReposition(ActorInfo)) { return; }
	}
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	if (AllowsAttackMove() && IsActive() && (bAttackMoveKeepDistance || IsRedZonePattern())) { StartAttackMove(); }
}

bool UStalkerAttackAbility::TryStartReposition(const FGameplayAbilityActorInfo* ActorInfo)
{
	ABossBaseCharacter* Boss = ActorInfo ? Cast<ABossBaseCharacter>(ActorInfo->AvatarActor.Get()) : nullptr;
	ABossAIController* AI = Boss ? Cast<ABossAIController>(Boss->GetController()) : nullptr;
	if (!Boss || !AI || !IsValid(AI->TargetActor) || !Boss->GetCharacterMovement()->IsMovingOnGround()) { return false; }

	const FVector Location = Boss->GetActorLocation();
	const FVector ToBoss = (Location - AI->TargetActor->GetActorLocation()).GetSafeNormal2D();
	const float Distance = FVector::Dist2D(Location, AI->TargetActor->GetActorLocation());
	const FStalkerRepositionOption* Option = RepositionOptions.FindByPredicate([Distance](const FStalkerRepositionOption& O)
	{
		return Distance >= O.MinTargetDistance && Distance <= O.MaxTargetDistance;
	});
	if (!Option || ToBoss.IsNearlyZero() || FMath::Abs(Option->TargetDistance - Distance) <= RepositionTolerance) { return false; }

	// 거리 성분(물러남/다가감)과 옆 성분을 섞는다. 옆은 무작위 쪽부터, 막혔으면 반대쪽, 그래도 막히면 곧장 간다.
	const bool bAway = Option->TargetDistance > Distance;
	const FVector Radial = bAway ? ToBoss : -ToBoss;
	const FVector Side = FVector::CrossProduct(FVector::UpVector, ToBoss);
	const float RadialPart = FMath::Sqrt(FMath::Max(0.0f, 1.0f - FMath::Square(Option->StrafeRatio)));
	const float Needed = FMath::Abs(Option->TargetDistance - Distance);
	const float RadialSpeed = Option->Speed * RadialPart;
	const float Duration = RadialSpeed > KINDA_SMALL_NUMBER ? FMath::Min(Option->MaxDuration, Needed / RadialSpeed) : Option->MaxDuration;
	// 몽타주에 루트 모션이 있으면(빠른 이동) 애니메이션이 직접 몸을 옮긴다. 발이 땅을 디딘 채 움직이도록 일정 힘을 쓰지 않고,
	// 필요한 거리에 맞춰 루트 모션 배율만 조절한다. 방향은 애니메이션이 정한다(옆 섞기 없음).
	const bool bRootMotion = Option->Montage && Option->Montage->HasRootMotion();
	float RootScale = 1.0f;
	FVector Direction = FVector::ZeroVector;
	if (bRootMotion)
	{
		const FVector Authored = Boss->GetMesh()->GetComponentTransform().TransformVector(
			Option->Montage->ExtractRootMotionFromTrackRange(0.0f, Option->Montage->GetPlayLength(), FAnimExtractContext()).GetTranslation());
		const float AuthoredDistance = Authored.Size2D();
		if (AuthoredDistance < 1.0f) { return false; }
		RootScale = FMath::Clamp(Needed / AuthoredDistance, RepositionRootMotionScaleRange.X, RepositionRootMotionScaleRange.Y);
		Direction = Authored.GetSafeNormal2D();
		if (!BossMovementSafety::GroundPath(Boss, Location, Location + Direction * AuthoredDistance * RootScale)) { return false; }
	}
	else
	{
		const float Sign = FMath::RandBool() ? 1.0f : -1.0f;
		const float Ratios[3][2] = {{Option->StrafeRatio, Sign}, {Option->StrafeRatio, -Sign}, {0.0f, 1.0f}};
		for (const auto& R : Ratios)
		{
			const FVector Candidate = (Radial * FMath::Sqrt(FMath::Max(0.0f, 1.0f - R[0] * R[0])) + Side * (R[0] * R[1])).GetSafeNormal2D();
			const float Length = Option->Speed * (R[0] > 0.0f ? Duration : Needed / Option->Speed);
			if (BossMovementSafety::GroundPath(Boss, Location, Location + Candidate * Length))
			{
				Direction = Candidate;
				break;
			}
		}
		if (Direction.IsNearlyZero()) { return false; }
	}

	UCharacterMovementComponent* Movement = Boss->GetCharacterMovement();
	bSavedOrientToMovement = Movement->bOrientRotationToMovement;
	bSavedControllerDesiredRotation = Movement->bUseControllerDesiredRotation;
	bSavedControllerYaw = Boss->bUseControllerRotationYaw;
	Movement->bOrientRotationToMovement = false;
	Movement->bUseControllerDesiredRotation = false;
	Boss->bUseControllerRotationYaw = false;
	AI->StopMovement();
	Movement->StopMovementImmediately();

	bRepositioning = true;
	bMovingAway = bAway;
	bRepositionRadial = RadialPart > 0.3f;
	RepositionGoal = Option->TargetDistance;
	RepositionElapsed = 0.0f;
	RepositionDuration = FMath::Min(Option->MaxDuration, Duration + 0.25f);
	bRootMotionReposition = bRootMotion;
	if (bRootMotion)
	{
		SavedRootMotionScale = Boss->GetAnimRootMotionTranslationScale();
		Boss->SetAnimRootMotionTranslationScale(RootScale);
	}
	else
	{
		RepositionTask = UAbilityTask_ApplyRootMotionConstantForce::ApplyRootMotionConstantForce(this, TEXT("StalkerReposition"),
			Direction, Option->Speed, -1.0f, false, nullptr, ERootMotionFinishVelocityMode::SetVelocity, FVector::ZeroVector, 0.0f, true);
		RepositionTask->ReadyForActivation();
	}
	RepositionMontage = Option->Montage;
	if (UAnimInstance* Anim = RepositionMontage ? Boss->GetMesh()->GetAnimInstance() : nullptr)
	{
		Anim->Montage_Play(RepositionMontage);
	}
	AI->DecisionReason = bAway ? TEXT("Stalker reposition: backing off") : TEXT("Stalker reposition: closing in");
	const int32 Serial = ++RepositionSerial;
	Boss->GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this, &ThisClass::TickReposition, Serial));
	return true;
}

void UStalkerAttackAbility::TickReposition(int32 Serial)
{
	if (!bRepositioning || Serial != RepositionSerial || !IsActive()) { return; }
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	ABossAIController* AI = Boss ? Cast<ABossAIController>(Boss->GetController()) : nullptr;
	if (!Boss || !AI || !IsValid(AI->TargetActor) || Boss->IsDead() || Boss->IsStaggered())
	{
		FinishReposition();
		return;
	}
	const float DeltaSeconds = Boss->GetWorld()->GetDeltaSeconds();
	RepositionElapsed += DeltaSeconds;

	// 걷는 동안 타겟을 계속 바라본다(뒷걸음/옆걸음).
	const FVector ToTarget = AI->TargetActor->GetActorLocation() - Boss->GetActorLocation();
	FRotator Rotation = Boss->GetActorRotation();
	Rotation.Yaw = FMath::FixedTurn(Rotation.Yaw, ToTarget.Rotation().Yaw, RepositionTurnSpeed * DeltaSeconds);
	Boss->SetActorRotation(Rotation);

	const float Distance = ToTarget.Size2D();
	bool bReached = bRepositionRadial && (bMovingAway ? Distance >= RepositionGoal - RepositionTolerance * 0.5f
		: Distance <= RepositionGoal + RepositionTolerance * 0.5f);
	bool bTimeUp = RepositionElapsed >= RepositionDuration;
	if (bRootMotionReposition)
	{
		// 루트 모션 이동은 몽타주가 끝(제동, 발 정리)까지 재생되어야 끝난다. 공격 몽타주로 블렌드되는 만큼 앞당긴다.
		UAnimInstance* Anim = Boss->GetMesh()->GetAnimInstance();
		bReached = false;
		bTimeUp = !Anim || !Anim->Montage_IsPlaying(RepositionMontage)
			|| Anim->Montage_GetPosition(RepositionMontage) >= RepositionMontage->GetPlayLength() - RepositionMontageBlendOut;
	}
	if (bReached || bTimeUp || !Boss->GetCharacterMovement()->IsMovingOnGround())
	{
		FinishReposition();
		return;
	}
	Boss->GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this, &ThisClass::TickReposition, Serial));
}

void UStalkerAttackAbility::StopRepositionMovement()
{
	bRepositioning = false;
	++RepositionSerial;
	if (RepositionTask)
	{
		RepositionTask->EndTask();
		RepositionTask = nullptr;
	}
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	if (!Boss) { return; }
	if (bRootMotionReposition)
	{
		Boss->SetAnimRootMotionTranslationScale(SavedRootMotionScale);
		bRootMotionReposition = false;
	}
	UCharacterMovementComponent* Movement = Boss->GetCharacterMovement();
	Movement->StopMovementImmediately();
	Movement->bOrientRotationToMovement = bSavedOrientToMovement;
	Movement->bUseControllerDesiredRotation = bSavedControllerDesiredRotation;
	Boss->bUseControllerRotationYaw = bSavedControllerYaw;
	if (UAnimInstance* Anim = RepositionMontage ? Boss->GetMesh()->GetAnimInstance() : nullptr)
	{
		Anim->Montage_Stop(RepositionMontageBlendOut, RepositionMontage);
	}
	RepositionMontage = nullptr;
}

void UStalkerAttackAbility::FinishReposition()
{
	StopRepositionMovement();
	if (!IsActive()) { return; }
	// 원래 공격 흐름(파생 GA 포함)을 처음부터 시작한다. 이동 정책은 위에서 되돌렸으므로 기반 GA가 원래 값을 저장한다.
	bResumingAttack = true;
	ActivateAbility(SavedHandle, SavedActorInfo, SavedActivationInfo, bHasSavedTrigger ? &SavedTrigger : nullptr);
	bResumingAttack = false;
}

void UStalkerAttackAbility::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (bRepositioning) { StopRepositionMovement(); }
	StopAttackMove();
	// 몽타주가 Anchored 구간 중간에 끊겨도 태그가 남지 않게 한다.
	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		ASC->SetLooseGameplayTagCount(BossGameplayTags::State_Anchored, 0);
	}
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

bool UStalkerAttackAbility::IsRedZonePattern() const
{
	// 레드 패턴 = 시트 적정 거리의 최대가 레드 존 안(집게 거리)인 패턴. 존 표시 없이 거리만으로 가른다.
	const FGameplayAbilitySpec* Spec = GetCurrentAbilitySpec();
	const UBossPatternData* Pattern = Spec ? Cast<UBossPatternData>(Spec->SourceObject.Get()) : nullptr;
	const ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	const AStalkerAIController* AI = Boss ? Cast<AStalkerAIController>(Boss->GetController()) : nullptr;
	return Pattern && AI && Pattern->IdealMaxDistance <= AI->RedRange.Y + 1.0f;
}

void UStalkerAttackAbility::StartAttackMove()
{
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	if (bAttackMoving || !Boss) { return; }
	// 몽타주 루트 모션(있다면) 위에 더하는 속도. 매 틱 Force를 바꾼다.
	TSharedPtr<FRootMotionSource_ConstantForce> Source = MakeShared<FRootMotionSource_ConstantForce>();
	Source->InstanceName = TEXT("StalkerAttackMove");
	Source->AccumulateMode = ERootMotionAccumulateMode::Additive;
	Source->Priority = 4;
	Source->Force = FVector::ZeroVector;
	Source->Duration = -1.0f;
	Source->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::MaintainLastRootMotionVelocity;
	Source->Settings.SetFlag(ERootMotionSourceSettingsFlags::IgnoreZAccumulate);
	AttackMoveRootMotionID = Boss->GetCharacterMovement()->ApplyRootMotionSource(Source);
	AttackMoveVelocity = FVector::ZeroVector;
	AttackMoveDir = 0;
	bAttackMoving = true;
	const int32 Serial = ++AttackMoveSerial;
	Boss->GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this, &ThisClass::TickAttackMove, Serial));
}

void UStalkerAttackAbility::StopAttackMove()
{
	if (!bAttackMoving) { return; }
	bAttackMoving = false;
	++AttackMoveSerial;
	if (ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo()))
	{
		Boss->GetCharacterMovement()->RemoveRootMotionSourceByID(AttackMoveRootMotionID);
	}
	AttackMoveRootMotionID = 0;
	AttackMoveVelocity = FVector::ZeroVector;
}

void UStalkerAttackAbility::TickAttackMove(int32 Serial)
{
	if (!bAttackMoving || Serial != AttackMoveSerial || !IsActive()) { return; }
	ABossBaseCharacter* Boss = Cast<ABossBaseCharacter>(GetAvatarActorFromActorInfo());
	const AStalkerAIController* AI = Boss ? Cast<AStalkerAIController>(Boss->GetController()) : nullptr;
	if (!Boss || !AI || !IsValid(AI->TargetActor))
	{
		StopAttackMove();
		return;
	}
	const float DeltaSeconds = Boss->GetWorld()->GetDeltaSeconds();
	const float Speed = AttackMoveSpeed > 0.0f ? AttackMoveSpeed : Boss->GetCharacterMovement()->MaxWalkSpeed;
	const FVector ToTarget = AI->TargetActor->GetActorLocation() - Boss->GetActorLocation();
	const float Distance = ToTarget.Size2D();
	// 준비 이동(도약 등), 후딜(옵션), 경직/사망, 공중에서는 움직이지도 돌지도 않는다.
	// 추적 구간(선딜)은 기존 추적과 GA별 맞춤 걸음(LegSweep 등)이 몸을 움직이므로 겹치지 않게 쉰다.
	// 집게·다리가 땅에 박힌 구간(Anchored 노티파이)에는 즉시 멈춘다.
	const UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	const bool bAnchored = ASC && ASC->HasMatchingGameplayTag(BossGameplayTags::State_Anchored);
	const bool bHalt = bAnchored || Boss->IsDead() || Boss->IsStaggered() || !Boss->GetCharacterMovement()->IsMovingOnGround()
		|| (Boss->IsTrackingAttackTarget() && (!bAttackMoveKeepDistance || WalksDuringTracking()))
		|| AttackPhase == EBossAttackPhase::Preparation || AttackPhase == EBossAttackPhase::Inactive
		|| (AttackPhase == EBossAttackPhase::Recovery && !bMoveDuringRecovery);
	FVector Desired = FVector::ZeroVector;
	if (!bHalt && bAttackMoveKeepDistance)
	{
		// 거리 유지: 오차에 비례한 앞뒤 이동만(회전은 추적 구간). 데드존 안이면 정지.
		const float Error = Distance - AttackMoveKeepDistance;
		float SignedSpeed = 0.0f;
		if (FMath::Abs(Error) > AttackMoveKeepTolerance)
		{
			const float Excess = Error - FMath::Sign(Error) * AttackMoveKeepTolerance;
			SignedSpeed = FMath::Clamp(Excess / AttackMoveKeepResponse, -Speed * AttackMoveKeepBackScale, Speed);
		}
		Desired = ToTarget.GetSafeNormal2D() * SignedSpeed;
		if (!Desired.IsNearlyZero() && !BossMovementSafety::GroundPath(Boss, Boss->GetActorLocation(),
			Boss->GetActorLocation() + Desired.GetSafeNormal2D() * 200.0f))
		{
			Desired = FVector::ZeroVector;
		}
	}
	else if (!bHalt)
	{
		// 판정 중에는 느리게 돈다(옆으로 피하는 회피가 통하게).
		const float TurnSpeed = AttackPhase == EBossAttackPhase::Active ? AttackMoveActiveTurnSpeed : AttackMoveTurnSpeed;
		FRotator Rotation = Boss->GetActorRotation();
		Rotation.Yaw = FMath::FixedTurn(Rotation.Yaw, ToTarget.Rotation().Yaw, TurnSpeed * DeltaSeconds);
		Boss->SetActorRotation(Rotation);
		// 목표 존 밖으로 나가면 따라가기 시작해서(멀면 다가가고, 너무 가까우면 물러난다) 경계 안쪽 StopDepth까지
		// 들어와야 멈춘다. 존 안이면 제자리.
		// 레드 패턴만 쓰므로 목표 존과 상관없이 집게 거리(레드)에 붙는다.
		const FVector2D Range = AI->RedRange;
		if (Distance > Range.Y) { AttackMoveDir = 1; }
		else if (Range.X > 0.0f && Distance < Range.X) { AttackMoveDir = -1; }
		else if ((AttackMoveDir > 0 && Distance < Range.Y - AttackMoveStopDepth)
			|| (AttackMoveDir < 0 && Distance > Range.X + AttackMoveStopDepth)) { AttackMoveDir = 0; }
		Desired = ToTarget.GetSafeNormal2D() * (static_cast<float>(AttackMoveDir) * Speed);
		// 앞쪽 바닥이 끊기면 멈춘다(물러날 때는 뒤쪽).
		if (!Desired.IsNearlyZero() && !BossMovementSafety::GroundPath(Boss, Boss->GetActorLocation(),
			Boss->GetActorLocation() + Desired.GetSafeNormal2D() * 200.0f))
		{
			Desired = FVector::ZeroVector;
		}
	}
	AttackMoveVelocity = bAnchored ? FVector::ZeroVector
		: FMath::VInterpConstantTo(AttackMoveVelocity, Desired, DeltaSeconds, Speed / AttackMoveAccelTime);
	if (const TSharedPtr<FRootMotionSource> Source = Boss->GetCharacterMovement()->GetRootMotionSourceByID(AttackMoveRootMotionID))
	{
		static_cast<FRootMotionSource_ConstantForce*>(Source.Get())->Force = AttackMoveVelocity;
	}
	Boss->GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this, &ThisClass::TickAttackMove, Serial));
}

float UStalkerAttackAbility::GetTimeToCommit(const ABossBaseCharacter* Boss) const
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
