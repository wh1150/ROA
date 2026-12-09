#include "TerGA_SniperWalkerAttack.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Character/TerCharacter.h"
#include "Character/TerSniperRifleWalkerCharacter.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Combat/TerEnemyCombatComponent.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Common/TerEnemyNativeGameplayTags.h"
#include "Components/SkeletalMeshComponent.h"
#include "Controller/TerWalkerAIController.h"
#include "Engine/World.h"
#include "Sound/TerSoundSubsystem.h"
#include "TimerManager.h"

namespace TerSniperAttackPrivate
{
	float AngleBetweenDegrees(const FVector& A, const FVector& B)
	{
		const double Dot = FVector::DotProduct(A.GetSafeNormal(), B.GetSafeNormal());
		return static_cast<float>(FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Dot, -1.0, 1.0))));
	}
}

UTerGA_SniperWalkerAttack::UTerGA_SniperWalkerAttack()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;

	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Reacting);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Dead);

	FGameplayTagContainer Tags = GetAssetTags();
	Tags.AddTag(TerEnemyNativeGameplayTags::Ability_SniperWalkerAttack);
	SetAssetTags(Tags);
}

void UTerGA_SniperWalkerAttack::SetAttackDamage(float InDamage, float InPoiseDamage)
{
	Damage = InDamage;
	PoiseDamage = InPoiseDamage;
}

void UTerGA_SniperWalkerAttack::AbortAttackGA()
{
	if (!IsActive()) return;
	// 상태 전환에 따른 취소는 현재 상태가 처리하므로 완료 이벤트를 보내지 않는다.
	bSendCompletionEvent = false;
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}

void UTerGA_SniperWalkerAttack::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	bPausedByHitReaction = false;
	bSendCompletionEvent = true;
	bLostTarget = false;

	ATerSniperRifleWalkerCharacter* Enemy = Cast<ATerSniperRifleWalkerCharacter>(GetAvatarActorFromActorInfo());
	if (!IsValid(Enemy) || !IsValid(Enemy->TargetPlayer) || !IsValid(Enemy->AIController))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ActiveEnemy = Enemy;
	TargetPlayer = Enemy->TargetPlayer;
	Enemy->CombatComponent->OnReactionFinished.AddUniqueDynamic(this, &ThisClass::HandleReactionFinished);
	EnemyAnimInstance = Enemy->GetMesh()->GetAnimInstance();
	
	// AO 가 아직 블렌드 중일 수 있으므로 임시 기준점을 잡고, 블렌드가 끝나면 UpdateAim 에서 다시 잡는다.
	FVector MuzzleStart;
	FVector MuzzleDirection;
	if (Enemy->GetMuzzleRay(MuzzleStart, MuzzleDirection)) Enemy->InitializeAimReference(MuzzleStart, MuzzleDirection);
	bAimReferenceCaptured = false;
	ResetAimAcquire();
	Enemy->bAimOffsetEnabled = true;

	// 미발견 상태의 조준에서 이어서 플레이어로 돌린다.
	CurrentAimDirection = Enemy->AimWorldRotation.Vector();
	WarningProgress = Enemy->LaserWarningProgress;
	HiddenStartTime = -1.0;
	SprintStartTime = -1.0;
	LastTickTime = GetWorld()->GetTimeSeconds();
	AimPoseReadyTime = LastTickTime + AimPoseBlendInTime;

	ScheduleTick();
}

void UTerGA_SniperWalkerAttack::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (!IsActive()) return;

	bPausedByHitReaction = false;

	ATerSniperRifleWalkerCharacter* Enemy = ActiveEnemy.Get();
	CancelFireWarning(Enemy);
	if (IsValid(Enemy))
	{
		Enemy->CombatComponent->OnReactionFinished.RemoveDynamic(this, &ThisClass::HandleReactionFinished);
		UAnimInstance* AnimInstance = EnemyAnimInstance.Get();
		if (bWasCancelled && IsValid(AnimInstance) && IsValid(ActiveFireMontage))
		{
			AnimInstance->Montage_Stop(0.1f, ActiveFireMontage);
		}
		Enemy->CombatComponent->NotifyAttackEnd();
		Enemy->FadeOutLaserWarning();

		// 피격·사망이 상태를 넘겨받는 경우 이벤트를 보내지 않는다.
		const bool bReactionOwnsState = Enemy->CombatComponent->IsReacting() || Enemy->CombatComponent->IsDead();
		if (IsValid(Enemy->AIController) && !bReactionOwnsState && bSendCompletionEvent)
		{
			const FGameplayTag EventTag = bLostTarget ? TerEnemyNativeGameplayTags::Enemy_TargetLost
				: bWasCancelled ? TerEnemyNativeGameplayTags::Enemy_AttackFailed : TerEnemyNativeGameplayTags::Enemy_AttackFinished;
			Enemy->AIController->SendAIEvent(EventTag);
		}
	}

	ActiveEnemy.Reset();
	TargetPlayer.Reset();
	ActiveFireMontage = nullptr;

	FTimerManager& TimerManager = GetWorld()->GetTimerManager();
	TimerManager.ClearTimer(TickTimerHandle);
	TimerManager.ClearTimer(ResumeAfterReactionTimerHandle);

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

// 렌더 프레임마다 갱신한다. 게임 시간 간격 타이머는 고주사율이나 월드 감속 중에 갱신을 건너뛴다.
void UTerGA_SniperWalkerAttack::ScheduleTick()
{
	if (!IsActive()) return;
	TickTimerHandle = GetWorld()->GetTimerManager().SetTimerForNextTick(this, &ThisClass::TickAttack);
}

void UTerGA_SniperWalkerAttack::TickAttack()
{
	if (!IsActive()) return;

	ATerSniperRifleWalkerCharacter* Enemy = ActiveEnemy.Get();
	if (!IsValid(Enemy) || !TargetPlayer.IsValid() || Enemy->TargetPlayer != TargetPlayer.Get())
	{
		FinishLostTarget();
		return;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	const float DeltaTime = static_cast<float>(Now - LastTickTime);
	LastTickTime = Now;

	// 피격 중에는 조준 방향을 그대로 두고 경고만 낮춘다. 레이저는 계속 총열 선을 따른다.
	if (bPausedByHitReaction)
	{
		UpdateWarning(*Enemy, false, DeltaTime);
		Enemy->HoldAim(DeltaTime);
		ScheduleTick();
		return;
	}

	// 가려지거나 감지 범위를 벗어나면 에임과 레이저를 그대로 둔 채 대기하다가 미발견 상태로 돌아간다.
	if (!Enemy->CanSeeTarget())
	{
		if (HiddenStartTime < 0.0)
		{
			HiddenStartTime = Now;
			bOccludedTrackingDone = false;
		}
		UpdateWarning(*Enemy, false, DeltaTime);
		if (Now - HiddenStartTime >= Enemy->LoseTargetDelay)
		{
			FinishLostTarget();
			return;
		}

		// 바로 멈추면 레이저가 플레이어의 이전 위치 허공에서 끝난다. 레이저가 장애물에 막힐 때까지 잠깐 더 따라간 뒤 멈춘다.
		if (!bOccludedTrackingDone)
		{
			if (Enemy->bLaserBlockedByWorld || Now - HiddenStartTime >= Enemy->OccludedTrackDuration
				|| IsTrackingSuspended(*Enemy, Now) || !Enemy->GetPlayerAimLocation(CurrentPlayerAimLocation))
			{
				bOccludedTrackingDone = true;
				ResetAimAcquire();
			}
			else
			{
				UpdateAim(*Enemy, DeltaTime);
			}
		}
		if (bOccludedTrackingDone) Enemy->HoldAim(DeltaTime);
		ScheduleTick();
		return;
	}
	HiddenStartTime = -1.0;
	
	const bool bFireWarningActive = FireWarningEndTime >= 0.0;
	const bool bTrackingSuspended = IsTrackingSuspended(*Enemy, Now);

	if (bFireWarningActive && (Enemy->bPlayerDead || Enemy->CombatComponent->IsDead()))
	{
		UpdateWarning(*Enemy, false, DeltaTime);
		ScheduleTick();
		return;
	}

	if (bTrackingSuspended)
	{
		ResetAimAcquire();
		Enemy->HoldAim(DeltaTime);

		if (!bFireWarningActive)
		{
			UpdateWarning(*Enemy, false, DeltaTime);
			ScheduleTick();
			return;
		}
	}
	else
	{
		if (!Enemy->GetPlayerAimLocation(CurrentPlayerAimLocation))
		{
			FinishLostTarget();
			return;
		}

		const float YawToPlayer = (TargetPlayer->GetActorLocation() - Enemy->GetActorLocation()).Rotation().Yaw;
		if (FMath::Abs(FMath::FindDeltaAngleDegrees(Enemy->GetActorRotation().Yaw, YawToPlayer)) >= Enemy->TurnTriggerAngle
			|| FMath::Abs(Enemy->ContinuousAimYaw) >= Enemy->TurnTriggerAngle)
		{
			Enemy->TryTurnTowardYaw(YawToPlayer);
		}

		UpdateAim(*Enemy, DeltaTime);
	}

	if (bFireWarningActive)
	{
		if (Now >= FireWarningEndTime)
		{
			FireWarningEndTime = -1.0;
			const bool bWarningDodged = Enemy->EndFireWarning(TargetPlayer.Get());
			FireOnce(bWarningDodged);
		}

		ScheduleTick();
		return;
	}

	// 조준이 플레이어 방향 오차 안이고, 실제로 그려진 레이저가 플레이어에 닿아 있으면 경고를 진행한다.
	// 총열 각도를 0.5° 로 비교하면 이동 중 총열 포즈 지연·걷기 흔들림만으로도 매 프레임 벗어나 경고가 진행되지 않는다.
	// 격발 간격 중에는 플레이어가 조준돼도 경고를 진행하지 않는다.
	const bool bCharging = bAimLocked && Enemy->bLaserHitTarget && Enemy->IsFireReady()
	&& !Enemy->bPlayerDead && !Enemy->CombatComponent->IsDead();

	if (UpdateWarning(*Enemy, bCharging, DeltaTime))
	{
		FireWarningEndTime = Now + 0.4;
		Enemy->BeginFireWarning(TargetPlayer.Get());
	}

	ScheduleTick();
}

void UTerGA_SniperWalkerAttack::UpdateAim(ATerSniperRifleWalkerCharacter& Enemy, float DeltaTime)
{
	FVector MuzzleStart;
	FVector MuzzleForward;
	if (!Enemy.GetMuzzleRay(MuzzleStart, MuzzleForward)) return;

	if (GetWorld()->GetTimeSeconds() >= AimPoseReadyTime)
	{
		if (!bAimReferenceCaptured)
		{
			// AO 블렌드가 끝난 첫 갱신에서 조준 자세의 실제 총열 선으로 기준점을 다시 잡는다.
			Enemy.InitializeAimReference(MuzzleStart, MuzzleForward);
			bAimReferenceCaptured = true;
		}
		else
		{
			Enemy.UpdateAimFeedback(MuzzleStart, MuzzleForward);
		}
	}

	// 조준은 애니메이션으로 움직이는 총구가 아니라 AO 포즈와 같은 고정 기준점에서 계산한다.
	const float ReferenceYaw = (CurrentPlayerAimLocation - Enemy.GetActorLocation()).Rotation().Yaw;
	const FVector AimOrigin = Enemy.GetAimReferenceLocation(ReferenceYaw);

	// 근접 시 조준점을 기준점→플레이어 방향 그대로 MinAimDistance 까지 연장해 총구 앞에 둔다.
	const FVector ToPlayer = CurrentPlayerAimLocation - AimOrigin;
	FRotator AimDirectionRotation = ToPlayer.IsNearlyZero() ? Enemy.GetActorRotation() : ToPlayer.Rotation();
	AimDirectionRotation.Pitch = FMath::Clamp(AimDirectionRotation.Pitch, -Enemy.MaxAimPitch, Enemy.MaxAimPitch);
	const FVector AimPoint = AimOrigin + AimDirectionRotation.Vector() * FMath::Max(ToPlayer.Size(), Enemy.MinAimDistance);

	const FVector ToAimPoint = AimPoint - AimOrigin;
	const FRotator DesiredRotation = ToAimPoint.IsNearlyZero() ? MuzzleForward.Rotation() : ToAimPoint.Rotation();
	// 조준 = 플레이어 방향 + 남은 오차. 플레이어 움직임은 그대로 따라가고, 남은 오차만 클수록 빠르게·작을수록 느리게 0 으로 보간한다.
	// 오차 안에 들어온 순간 정확한 방향으로 맞추면 레이저 끝이 눈에 띄게 튀므로 끝까지 보간한다.
	if (!bAimErrorValid)
	{
		const FRotator CurrentRotation = CurrentAimDirection.IsNearlyZero() ? DesiredRotation : CurrentAimDirection.Rotation();
		AimError = (CurrentRotation - DesiredRotation).GetNormalized();
		bAimErrorValid = true;
	}
	AimError = FMath::RInterpTo(AimError, FRotator::ZeroRotator, DeltaTime, Enemy.AimAcquireInterpSpeed);
	const FRotator AimRotation = (DesiredRotation + AimError).GetNormalized();
	bAimLocked = TerSniperAttackPrivate::AngleBetweenDegrees(AimRotation.Vector(), DesiredRotation.Vector()) <= Enemy.AimOnTargetTolerance;
	CurrentAimDirection = AimRotation.Vector();

	// 다음 갱신의 UpdateAimFeedback 이 총열과 비교할 논리 조준점
	Enemy.AimTargetWorldLocation = AimOrigin + CurrentAimDirection * ToAimPoint.Size();

	const FRotator PoseRotation = Enemy.GetAimPoseRotation(AimPoint, ReferenceYaw);
	const FRotator TrackingError = (AimRotation - DesiredRotation).GetNormalized();
	Enemy.AimWorldRotation = (PoseRotation + TrackingError).GetNormalized();
	Enemy.UpdateAimOffset(DeltaTime);
	Enemy.RequestLaserUpdate();
}

// 대쉬·저스트 회피·자신의 피격 중에는 추적을 멈춘다. Sprint 는 시작 후 SprintSuspendDuration 동안만 멈추고 이후에는 따라간다.
bool UTerGA_SniperWalkerAttack::IsTrackingSuspended(const ATerSniperRifleWalkerCharacter& Enemy, double Now)
{
	if (!Enemy.IsTargetSprinting())
	{
		SprintStartTime = -1.0;
	}
	else if (SprintStartTime < 0.0)
	{
		SprintStartTime = Now;
	}

	if (Enemy.IsTrackingSuspended()) return true;
	return SprintStartTime >= 0.0 && Now - SprintStartTime < Enemy.SprintSuspendDuration;
}

// WarningProgress 업데이트
bool UTerGA_SniperWalkerAttack::UpdateWarning(ATerSniperRifleWalkerCharacter& Enemy, bool bCharging, float DeltaTime)
{
	if (!bCharging)
	{
		CancelFireWarning(&Enemy);
		WarningProgress = FMath::FInterpTo(WarningProgress, 0.f, DeltaTime, Enemy.WarningDecaySpeed);
		if (WarningProgress <= KINDA_SMALL_NUMBER) WarningProgress = 0.f;
		Enemy.SetLaserWarningProgress(WarningProgress);
		return false;
	}
	
	WarningProgress = FMath::Min(1.f, WarningProgress + DeltaTime / FMath::Max(Enemy.WarningDuration, SMALL_NUMBER));
	Enemy.SetLaserWarningProgress(WarningProgress);
	return WarningProgress >= 1.f;
}

void UTerGA_SniperWalkerAttack::CancelFireWarning(ATerSniperRifleWalkerCharacter* Enemy)
{
	if (FireWarningEndTime < 0.0) return;

	FireWarningEndTime = -1.0;
	if (IsValid(Enemy))
	{
		Enemy->EndFireWarning();
	}
}

// 1회 격발. 총알은 발사 순간의 조준 부위 위치로 날아간다.
void UTerGA_SniperWalkerAttack::FireOnce(bool bWarningDodged)
{
	ATerSniperRifleWalkerCharacter* Enemy = ActiveEnemy.Get();
	if (!IsValid(Enemy) || !TargetPlayer.IsValid() || Enemy->TargetPlayer != TargetPlayer.Get())
	{
		FinishLostTarget();
		return;
	}
	
	FVector MuzzleStart;
	FVector MuzzleForward;
	if (!Enemy->GetMuzzleRay(MuzzleStart, MuzzleForward)) return;

	const FVector ShotDirection = (CurrentPlayerAimLocation - MuzzleStart).GetSafeNormal(UE_SMALL_NUMBER, MuzzleForward);
	const FVector TraceEnd = MuzzleStart + ShotDirection * Enemy->FireRange;
	ATerCharacter* Player = TargetPlayer.Get();

	Enemy->MarkFired();
	WarningProgress = 0.f;

	FHitResult Hit;
	const bool bHit = Enemy->TraceCombatLine(MuzzleStart, TraceEnd, Hit, bWarningDodged ? Player : nullptr);
	if (bHit)
	{
		if (ATerCharacter* HitPlayer = Cast<ATerCharacter>(Hit.GetActor()))
		{
			static const FName RifleShotHitId(TEXT("RifleShot"));
			FTerCombatHitDispatchParams Params;
			Params.SourceAbilitySystem = GetAbilitySystemComponentFromActorInfo();
			Params.SourceObject = this;
			Params.Target = HitPlayer;
			Params.HitResult = Hit;
			Params.HitId = RifleShotHitId;
			Params.AttackDirection = ShotDirection;
			Params.FixedDamage = Damage;
			Params.PoiseDamage = PoiseDamage;
			Params.bCanBeGuarded = true;
			Params.ReactionStage = TerCombatGameplayTags::Reaction_Large;
			Params.ReflectableShot = Enemy->MakeReflectableShot(Params.PoiseDamage, Params.HitResult);
			FTerCombatHitDispatcher::Dispatch(Params);
		}
	}

	UAnimInstance* AnimInstance = EnemyAnimInstance.Get();
	UAnimMontage* Montage = Enemy->GetFireMontage();
	if (IsValid(AnimInstance) && IsValid(Montage) && AnimInstance->Montage_Play(Montage) > 0.f)
	{
		ActiveFireMontage = Montage;
	}

	Enemy->PlayShotVFX(MuzzleStart, TraceEnd, ShotDirection, bHit ? Hit : FHitResult{});
	Enemy->BreakBreakablesAlongShot(MuzzleStart, bHit ? Hit.ImpactPoint : TraceEnd);
	
	if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(Enemy))
	{
		Sound->PlayAtLocation(TerEnemyNativeGameplayTags::Sound_Enemy_SniperWalker_Fire, MuzzleStart, Enemy);
	}
}

// 다음 조준 갱신에서 현재 조준 방향부터 다시 플레이어로 보간한다.
void UTerGA_SniperWalkerAttack::ResetAimAcquire()
{
	bAimLocked = false;
	bAimErrorValid = false;
}

void UTerGA_SniperWalkerAttack::FinishLostTarget()
{
	bLostTarget = true;
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

// 피격 시 추적을 멈춘다. 레이저는 계속 보인다.
void UTerGA_SniperWalkerAttack::PauseForHitReaction()
{
	if (!IsActive() || bPausedByHitReaction) return;

	bPausedByHitReaction = true;
	ResetAimAcquire();

	ATerSniperRifleWalkerCharacter* Enemy = ActiveEnemy.Get();
	CancelFireWarning(Enemy);
	
	UAnimInstance* AnimInstance = EnemyAnimInstance.Get();
	if (IsValid(AnimInstance) && IsValid(ActiveFireMontage))
	{
		AnimInstance->Montage_Stop(0.05f, ActiveFireMontage);
	}
}

void UTerGA_SniperWalkerAttack::HandleReactionFinished(FTerCombatReactionResult Result)
{
	if (!IsActive() || !bPausedByHitReaction) return;

	FTimerManager& TimerManager = GetWorld()->GetTimerManager();
	TimerManager.ClearTimer(ResumeAfterReactionTimerHandle);
	ResumeAfterReactionTimerHandle = TimerManager.SetTimerForNextTick(this, &ThisClass::ResumeAfterHitReaction);
}

// 피격 모션이 끝나면 재조준부터 다시 추적한다.
void UTerGA_SniperWalkerAttack::ResumeAfterHitReaction()
{
	if (!IsActive() || !bPausedByHitReaction) return;

	ATerSniperRifleWalkerCharacter* Enemy = ActiveEnemy.Get();
	if (!IsValid(Enemy) || Enemy->CombatComponent->IsDead())
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}

	// 같은 프레임에 새 피격으로 교체됐으면 아직 재개하지 않는다.
	if (Enemy->CombatComponent->IsReacting()) return;

	bPausedByHitReaction = false;
	ResetAimAcquire();
	// 넉백이 공격 종료까지 미뤄 둔 루트모션을 되돌린다. 격발은 이동 모션이 없으므로 GA 종료까지 기다릴 필요가 없고,
	// 기다리면 발견 상태 내내 Turn 애니가 몸을 돌리지 못한다.
	Enemy->CombatComponent->NotifyAttackEnd();
	// 피격 중 꺼졌던 AO 가 다시 블렌드되는 동안 총열 오차를 보정값에 쌓지 않는다.
	AimPoseReadyTime = GetWorld()->GetTimeSeconds() + AimPoseBlendInTime;
}
