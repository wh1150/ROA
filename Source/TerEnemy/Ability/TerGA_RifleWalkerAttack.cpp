#include "TerGA_RifleWalkerAttack.h"
#include "Character/TerRifleWalkerCharacter.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Controller/TerRifleWalkerAIController.h"
#include "Common/TerEnemyNativeGameplayTags.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Combat/TerEnemyCombatComponent.h"
#include "Character/TerCharacter.h"
#include "NiagaraSystem.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "Engine/World.h"
#include "Physics/TerPhysics.h"
#include "Sound/TerSoundSubsystem.h"
#include "TimerManager.h"

UTerGA_RifleWalkerAttack::UTerGA_RifleWalkerAttack()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
	
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Reacting);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Dead);
	
	FGameplayTagContainer Tags = GetAssetTags();
	Tags.AddTag(TerEnemyNativeGameplayTags::Ability_RifleWalkerAttack);
	SetAssetTags(Tags);
}

void UTerGA_RifleWalkerAttack::SetAttackDamage(float InDamage, float InPoiseDamage)
{
	Damage = InDamage;
	PoiseDamage = InPoiseDamage;
}

void UTerGA_RifleWalkerAttack::AbortAttackGA()
{
	if (!IsActive()) return;
	// 상태 전환에 따른 취소는 현재 상태가 처리하므로 공격 완료 전이를 추가하지 않는다.
	bSendCompletionEvent = false;
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}

void UTerGA_RifleWalkerAttack::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	
	ATerRifleWalkerCharacter* Enemy = Cast<ATerRifleWalkerCharacter>(GetAvatarActorFromActorInfo());
	ActiveEnemy = Enemy;
	TargetPlayer = Enemy->TargetPlayer;
	bPausedByLightReaction = false;
	bSendCompletionEvent = true;
	Enemy->CombatComponent->OnReactionFinished.AddUniqueDynamic(this, &ThisClass::HandleReactionFinished);
	StartWarning();
}

void UTerGA_RifleWalkerAttack::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (!IsActive()) return;
	
	StopLaserWarning();
	bPausedByLightReaction = false;
	
	ATerRifleWalkerCharacter* Enemy = ActiveEnemy.Get();
	if (IsValid(Enemy))
	{
		Enemy->CombatComponent->OnReactionFinished.RemoveDynamic(this, &ThisClass::HandleReactionFinished);
		if (IsValid(Enemy->AIController)) Enemy->AIController->CancelCombatMovement();
		UAnimInstance* AnimInstance = Enemy->GetMesh()->GetAnimInstance();
		if (bWasCancelled && IsValid(AnimInstance) && IsValid(ActiveFireMontage))
		{
			AnimInstance->Montage_Stop(0.1f, ActiveFireMontage);
		}
		UCharacterMovementComponent* Movement = Enemy->GetCharacterMovement();
		Movement->bUseControllerDesiredRotation = !Enemy->CombatComponent->IsReacting() && !Enemy->CombatComponent->IsDead();
		Movement->RotationRate.Yaw = Enemy->DefaultTurnRate;
		Enemy->CombatComponent->NotifyAttackEnd();
		Enemy->bAimOffsetEnabled = false;
		
		// 다른 task 처리가 우선되어야할 때 공격 관련 이벤트 안보냄.
		const bool bReactionOwnsState = Enemy->CombatComponent->IsReacting() || Enemy->CombatComponent->IsDead() || Enemy->bPlayerDead;
		if (IsValid(Enemy->AIController) && !bReactionOwnsState && bSendCompletionEvent)
		{
			const FGameplayTag EventTag = bWasCancelled ? TerEnemyNativeGameplayTags::Enemy_AttackFailed : TerEnemyNativeGameplayTags::Enemy_AttackFinished;
			Enemy->AIController->SendAIEvent(EventTag);
		}
	}

	ActiveEnemy.Reset();
	TargetPlayer.Reset();
	ActiveFireMontage = nullptr;
	
	FireCount = 0;
	
	FTimerManager& TimerManager = GetWorld()->GetTimerManager();
	TimerManager.ClearTimer(AttackPhaseTimerHandle);
	TimerManager.ClearTimer(ResumeAfterReactionTimerHandle);
	TimerManager.ClearTimer(LaserUpdateTimerHandle);
	
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

// 경고 시작
void UTerGA_RifleWalkerAttack::StartWarning()
{
	ATerRifleWalkerCharacter* Enemy = ActiveEnemy.Get();
	ATerCharacter* Player = TargetPlayer.Get();
	if (!IsValid(Enemy) || !IsValid(Player) || !IsValid(Enemy->AIController))
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}
	
	UCharacterMovementComponent* Movement = Enemy->GetCharacterMovement();
	Movement->bOrientRotationToMovement = false;
	Movement->bUseControllerDesiredRotation = false;
	
	// VFX Sapwn
	if (IsValid(Enemy->LaserWarningVFX))
	{
		ActiveLaserComponent = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, Enemy->LaserWarningVFX, Enemy->GetMuzzleLocation(), Enemy->GetActorRotation(), FVector::OneVector, false, false);
	}
	
	// AO 블렌드 중에 쓰는 임시 기준점. 블렌드가 끝나면 UpdateAimAndLaser 에서 다시 잡는다.
	FVector MuzzleStart;
	FVector MuzzleDirection;
	Enemy->GetMuzzleRay(MuzzleStart, MuzzleDirection);
	Enemy->InitializeAimReference(MuzzleStart, MuzzleDirection);
	bAimReferenceCaptured = false;
	Enemy->ContinuousAimYaw = 0.f;
	Enemy->AimWorldRotation = FRotator(0.f, Enemy->GetActorRotation().Yaw, 0.f);
	Enemy->bAimOffsetEnabled = true;

	AttackPhase = EAttackPhase::Warning;
	bWarningFinished = false;
	FireCount = 0;
	AimRepositionAttempts = 0;
	NextAimBlockCheckTime = 0.0;
	CurrentAimDirection = FVector::ZeroVector;
	WarningStartTime = GetWorld()->GetTimeSeconds();
	LastAimUpdateTime = WarningStartTime;
	AimPoseReadyTime = WarningStartTime + AimPoseBlendInTime;
	
	if (IsValid(ActiveLaserComponent))
	{
		ActiveLaserComponent->SetTickBehavior(ENiagaraTickBehavior::ForceTickLast);
	}

	UpdateAimAndLaser();
	if (!IsActive()) return;
	if (IsValid(ActiveLaserComponent))
	{
		ActiveLaserComponent->Activate(true);
	}

	FTimerManager& TimerManager = GetWorld()->GetTimerManager();
	LaserUpdateTimerHandle = TimerManager.SetTimerForNextTick(this, &ThisClass::TickLaserUpdate);

	if (Enemy->LaserWarningDuration > 0.f)
	{
		CastChecked<ATerRifleWalkerAIController>(Enemy->AIController)->StartAttackStrafe();
		TimerManager.SetTimer(AttackPhaseTimerHandle, this, &ThisClass::BeginBurst, Enemy->LaserWarningDuration, false);
		return;
	}

	BeginBurst();
}

// Reposition 종료 시 호출
void UTerGA_RifleWalkerAttack::OnAimRepositionFinished(bool bMoveSucceeded)
{
	if (!IsActive() || bPausedByLightReaction || AttackPhase != EAttackPhase::Repositioning) return;

	if (!bMoveSucceeded)
	{
		// 실패로 끝내면 Fire 상태가 공격을 바로 다시 시작해 경고 조준이 가려진 플레이어에게 즉시 붙는다.
		// 사선 확보는 공격 위치 이동 상태(MoveToAttackPosition)에 맡기도록 완료로 끝낸다.
		FinishAttack();
		return;
	}
	
	ResumeAfterAimReposition();
}

// 사선이 막혔을 때 플레이어 쪽으로 이동. 경고·Strafe 대기 중이면 남은 대기 시간을 멈춰 두었다가 이동이 끝나면 이어간다.
void UTerGA_RifleWalkerAttack::BeginAimReposition()
{
	// 재시도 횟수 체크
	constexpr int32 MaxAimRepositionAttempts = 2;
	if (AimRepositionAttempts >= MaxAimRepositionAttempts)
	{
		FinishAttack();
		return;
	}
	++AimRepositionAttempts;

	ATerRifleWalkerAIController* Controller = CastChecked<ATerRifleWalkerAIController>(ActiveEnemy->AIController);
	Controller->CancelCombatMovement();
	// 대기 타이머에서 남은 시간. BeginBurst 안에서 막힌 경우(실행 중 0, 이미 지워짐 -1)는 0 이하가 된다.
	FTimerManager& TimerManager = GetWorld()->GetTimerManager();
	RepositionRemainingTime = TimerManager.GetTimerRemaining(AttackPhaseTimerHandle);
	RepositionReturnPhase = AttackPhase;
	TimerManager.ClearTimer(AttackPhaseTimerHandle);
	AttackPhase = EAttackPhase::Repositioning;

	// Reposition 시작
	if (!Controller->StartAimReposition())
	{
		FinishAttack();
	}
}

// Reposition 이 끝나면 하던 단계로 돌아간다.
void UTerGA_RifleWalkerAttack::ResumeAfterAimReposition()
{
	if (RepositionRemainingTime <= 0.f)
	{
		BeginBurst();
		return;
	}

	// 경고·Strafe 대기 중이었으면 멈춘 지점부터 남은 대기를 이어간다. 바로 사격하면 버스트 간격이 짧아진다.
	ATerRifleWalkerCharacter* Enemy = ActiveEnemy.Get();
	AttackPhase = RepositionReturnPhase;
	if (AttackPhase == EAttackPhase::Warning)
	{
		WarningStartTime = GetWorld()->GetTimeSeconds() - (Enemy->LaserWarningDuration - RepositionRemainingTime);
	}
	CastChecked<ATerRifleWalkerAIController>(Enemy->AIController)->StartAttackStrafe();
	GetWorld()->GetTimerManager().SetTimer(AttackPhaseTimerHandle, this, &ThisClass::BeginBurst, RepositionRemainingTime, false);
}

// 실제 총열 선이 플레이어에 닿지만 그 앞을 장애물이 막고 있는지.
// 느린 추적으로 총열이 플레이어를 벗어난 동안 플레이어가 장애물 뒤로 간 경우는 Reposition 하지 않는다.
bool UTerGA_RifleWalkerAttack::IsAimLineBlockedBeforePlayer(const ATerRifleWalkerCharacter& Enemy, const ATerCharacter& Player) const
{
	FVector MuzzleStart;
	FVector MuzzleDirection;
	if (!Enemy.GetMuzzleRay(MuzzleStart, MuzzleDirection)) return false;

	FHitResult PlayerHit;
	const FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(RifleAimLinePlayer), false);
	if (!Player.GetCapsuleComponent()->LineTraceComponent(PlayerHit, MuzzleStart, MuzzleStart + MuzzleDirection * Enemy.FireRange, QueryParams)) return false;

	return CastChecked<ATerRifleWalkerAIController>(Enemy.AIController)->IsAimBlockedByWorld(MuzzleStart, PlayerHit.ImpactPoint, Enemy, Player);
}

// 경고·Strafe 중 총열 선 위의 플레이어가 장애물에 가려지면 Reposition 하고, Reposition 중 사선이 열리면 바로 멈추고 하던 단계로 돌아간다.
// 사격(WaitingForBurst, Firing) 중에는 버스트를 끊지 않는다.
void UTerGA_RifleWalkerAttack::CheckAimLineOfSight()
{
	if (!IsActive() || bPausedByLightReaction) return;
	if (AttackPhase != EAttackPhase::Warning && AttackPhase != EAttackPhase::Strafing && AttackPhase != EAttackPhase::Repositioning) return;

	const double Now = GetWorld()->GetTimeSeconds();
	if (Now < NextAimBlockCheckTime) return;
	constexpr double AimBlockCheckInterval = 0.1;
	NextAimBlockCheckTime = Now + AimBlockCheckInterval;

	ATerRifleWalkerCharacter* Enemy = ActiveEnemy.Get();
	ATerCharacter* Player = TargetPlayer.Get();
	if (!IsValid(Enemy) || !IsValid(Player) || !IsValid(Enemy->AIController)) return;

	if (AttackPhase != EAttackPhase::Repositioning)
	{
		if (IsAimLineBlockedBeforePlayer(*Enemy, *Player)) BeginAimReposition();
		return;
	}

	// Reposition 은 플레이어가 보이는 곳까지만 이동한다.
	FVector AimLocation;
	const FVector MuzzleLocation = Enemy->GetMuzzleLocation();
	if (MuzzleLocation.IsZero() || !Enemy->GetPlayerAimLocation(AimLocation)) return;

	ATerRifleWalkerAIController* Controller = CastChecked<ATerRifleWalkerAIController>(Enemy->AIController);
	if (!Controller->IsAimBlockedByWorld(MuzzleLocation, AimLocation, *Enemy, *Player))
	{
		AimRepositionAttempts = 0;
		Controller->CancelCombatMovement();
		ResumeAfterAimReposition();
	}
}

// 1회 격발
void UTerGA_RifleWalkerAttack::FireOnce()
{
	if (bPausedByLightReaction || !bWarningFinished 
		|| (AttackPhase != EAttackPhase::WaitingForBurst && AttackPhase != EAttackPhase::Firing)) return;

	ATerRifleWalkerCharacter* Enemy = ActiveEnemy.Get();
	if (!IsValid(Enemy) || !TargetPlayer.IsValid() || !IsValid(Enemy->AIController))
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}
	
	if (AttackPhase == EAttackPhase::WaitingForBurst)
	{
		AttackPhase = EAttackPhase::Firing;
	}
	
	const int32 ShotsPerBurst = FMath::Max(1, Enemy->ShotsPerBurst);
	const float ShotInterval = FMath::Max(0.01f, Enemy->ShotInterval);
	UAnimInstance* AnimInstance = Enemy->GetMesh()->GetAnimInstance();
	UAnimMontage* Montage = Enemy->GetFireMontage();
	if (IsValid(AnimInstance) && IsValid(Montage))
	{
		const bool bLastShotOfBurst = (FireCount + 1) % ShotsPerBurst == 0;
		const float PlayRate = bLastShotOfBurst ? 1.f : FMath::Max(1.f, Montage->GetPlayLength() / (ShotInterval * FMath::Max(Montage->RateScale, SMALL_NUMBER)));
		if (AnimInstance->Montage_Play(Montage, PlayRate, EMontagePlayReturnType::MontageLength, 0.f, false) > 0.f)
		{
			ActiveFireMontage = Montage;
		}
	}

	Enemy->PlayMuzzleFlash(LaserDirection);
	if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(Enemy))
	{
		static const FName SoundSocket(TEXT("weapon_r1"));
		Sound->PlayAtLocation(TerEnemyNativeGameplayTags::Sound_Enemy_RifleWalker_Fire, Enemy->GetMesh()->GetSocketLocation(SoundSocket), Enemy);
	}

	++FireCount;

	FTimerManager& TimerManager = GetWorld()->GetTimerManager();
	if (FireCount / ShotsPerBurst >= FMath::Max(1, Enemy->BurstCount))
	{
		AttackPhaseTimerHandle = TimerManager.SetTimerForNextTick(this, &ThisClass::FinishAttack);
	}
	else if (FireCount % ShotsPerBurst == 0)
	{
		AttackPhaseTimerHandle = TimerManager.SetTimerForNextTick(this, &ThisClass::StartStrafePhase);
	}
	else
	{
		TimerManager.SetTimer(AttackPhaseTimerHandle, this, &ThisClass::FireOnce, ShotInterval, false);
	}

	TraceFire();
}

void UTerGA_RifleWalkerAttack::FinishAttack()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

// Light 피격 시 공격 중단
void UTerGA_RifleWalkerAttack::PauseForLightReaction()
{
	if (!IsActive() || bPausedByLightReaction) return;

	bPausedByLightReaction = true;
	LightReactionStartTime = GetWorld()->GetTimeSeconds();

	FTimerManager& TimerManager = GetWorld()->GetTimerManager();
	TimerManager.PauseTimer(AttackPhaseTimerHandle);
	TimerManager.PauseTimer(LaserUpdateTimerHandle);
	
	if (IsValid(ActiveLaserComponent))
	{
		ActiveLaserComponent->SetPaused(true);
		ActiveLaserComponent->SetVisibility(false);
	}

	ATerRifleWalkerCharacter* Enemy = ActiveEnemy.Get();
	UAnimInstance* AnimInstance = IsValid(Enemy) ? Enemy->GetMesh()->GetAnimInstance() : nullptr;
	if (IsValid(Enemy))
	{
		if (IsValid(Enemy->AIController)) Enemy->AIController->CancelCombatMovement();
	}

	if (IsValid(AnimInstance) && IsValid(ActiveFireMontage))
	{
		AnimInstance->Montage_Stop(0.05f, ActiveFireMontage);
	}
}

// Laser 의 시작과 끝 위치, 진행도 파라미터 갱신
void UTerGA_RifleWalkerAttack::UpdateLaserNiagaraVariable()
{
	ATerRifleWalkerCharacter* Enemy = ActiveEnemy.Get();
	if (!IsValid(Enemy) || !IsValid(ActiveLaserComponent)) return;
	
	static const FName BeamStartName(TEXT("User.BeamStart"));
	static const FName BeamEndName(TEXT("User.BeamEnd"));
	const FVector BeamEnd = CurrentTraceStart + CurrentAimDirection * LaserLength;
	ActiveLaserComponent->SetWorldLocationAndRotation(CurrentTraceStart, LaserDirection.Rotation());
	ActiveLaserComponent->SetVariablePosition(BeamStartName, CurrentTraceStart);
	ActiveLaserComponent->SetVariablePosition(BeamEndName, BeamEnd);
	
	// 나이아가라 파라미터 User.WarningProgress 업데이트
	static const FName WarningProgressName(TEXT("User.WarningProgress"));
	// Reposition 동안에는 경고 진행을 멈춘다.
	const double Elapsed = AttackPhase == EAttackPhase::Repositioning ? Enemy->LaserWarningDuration - RepositionRemainingTime : GetWorld()->GetTimeSeconds() - WarningStartTime;
	const float Progress = bWarningFinished ? 1.f : static_cast<float>(FMath::Clamp(Elapsed / FMath::Max(Enemy->LaserWarningDuration, SMALL_NUMBER), 0.0, 1.0));
	ActiveLaserComponent->SetVariableFloat(WarningProgressName, Progress);
}

void UTerGA_RifleWalkerAttack::StopLaserWarning()
{
	if (IsValid(ActiveLaserComponent)) ActiveLaserComponent->DestroyComponent();
	ActiveLaserComponent = nullptr;
}

// Light 피격으로 공격 중단 후 피격 모션 끝나면 재개
void UTerGA_RifleWalkerAttack::ResumeAfterLightReaction()
{
	if (!IsActive() || !bPausedByLightReaction) return;

	ATerRifleWalkerCharacter* Enemy = ActiveEnemy.Get();
	if (!IsValid(Enemy) || !TargetPlayer.IsValid() || !IsValid(Enemy->AIController)
		|| Enemy->CombatComponent->IsDead())
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}

	// 같은 프레임에 새 피격으로 교체됐으면 아직 재개 안함. 연속 피격 시 잠깐동안 공격 재개 방지.
	if (Enemy->CombatComponent->IsReacting()) return;
	
	LastAimUpdateTime = GetWorld()->GetTimeSeconds();
	WarningStartTime += LastAimUpdateTime - LightReactionStartTime;
	bPausedByLightReaction = false;
	
	// 에임 오프셋(AO)이 상체에 완전히 적용될 때까지 걸리는 시간까지 기다린 후 UpdateAimFeedback 호출하기 위함.
	// 이 시간동안 보정 막지 않으면 이동자세와 AO자세가 섞여 생기는 오차가 보정값에 쌓여서 총이 지나치게 돌아갔다가 돌아오게 됨.
	AimPoseReadyTime = LastAimUpdateTime + AimPoseBlendInTime;
	
	if (FireCount / FMath::Max(1, Enemy->ShotsPerBurst) >= FMath::Max(1, Enemy->BurstCount))
	{
		FinishAttack();
		return;
	}
	
	if (AttackPhase == EAttackPhase::Strafing || AttackPhase == EAttackPhase::Warning)
	{
		CastChecked<ATerRifleWalkerAIController>(Enemy->AIController)->StartAttackStrafe();	
	}

	UpdateAimAndLaser();
	if (IsValid(ActiveLaserComponent))
	{
		UpdateLaserNiagaraVariable();
		ActiveLaserComponent->SetPaused(false);
		ActiveLaserComponent->SetVisibility(true);
	}

	FTimerManager& TimerManager = GetWorld()->GetTimerManager();
	TimerManager.UnPauseTimer(AttackPhaseTimerHandle);
	TimerManager.UnPauseTimer(LaserUpdateTimerHandle);

	if (AttackPhase == EAttackPhase::Repositioning)
	{
		if (!IsActive() || AttackPhase != EAttackPhase::Repositioning) return;

		ATerRifleWalkerAIController* Controller = CastChecked<ATerRifleWalkerAIController>(Enemy->AIController);
		if (!Controller->StartAimReposition())
		{
			EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		}
	}
}

// Strafe 설정 및 행동 시작
void UTerGA_RifleWalkerAttack::StartStrafePhase()
{
	if (!IsActive() || bPausedByLightReaction) return;

	ATerRifleWalkerCharacter* Enemy = ActiveEnemy.Get();
	if (!IsValid(Enemy) || !TargetPlayer.IsValid() || !IsValid(Enemy->AIController))
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}

	AttackPhase = EAttackPhase::Strafing;

	if (Enemy->bPlayerDead)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}

	// 플레이어가 장애물 뒤에 있으면 사선이 열린 Strafe 위치가 없어 실패한다. 이때 GA 를 끝내면 Fire 상태가 공격을 다시 시작해
	// 경고 조준이 가려진 플레이어에게 즉시 붙으므로, 공격은 유지하고 막힌 사선은 CheckAimLineOfSight 의 Reposition 에 맡긴다.
	CastChecked<ATerRifleWalkerAIController>(Enemy->AIController)->StartAttackStrafe();
	GetWorld()->GetTimerManager().SetTimer(AttackPhaseTimerHandle, this, &ThisClass::BeginBurst, 1.0f, false);
}

bool UTerGA_RifleWalkerAttack::TraceCombatLine(const ATerRifleWalkerCharacter& Enemy, const FVector& TraceEnd, FHitResult& OutHit) const
{
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(RifleShot), false, &Enemy);

	while (GetWorld()->LineTraceSingleByChannel(OutHit, CurrentTraceStart, TraceEnd, TerTraceChannel::Combat, QueryParams))
	{
		const ATerWalkerCharacter* Walker = Cast<ATerWalkerCharacter>(OutHit.GetActor());
		if (!Walker) return true;

		QueryParams.AddIgnoredActor(Walker);
	}

	return false;
}

// 에임과 레이저 업데이트
void UTerGA_RifleWalkerAttack::UpdateAimAndLaser()
{
	if (!IsActive() || bPausedByLightReaction) return;

	ATerRifleWalkerCharacter* Enemy = ActiveEnemy.Get();
	FVector PlayerAimLocation;
	FVector MuzzleForward;
	if (!IsValid(Enemy) || !TargetPlayer.IsValid() || !Enemy->GetPlayerAimLocation(PlayerAimLocation)
		|| !Enemy->GetMuzzleRay(CurrentTraceStart, MuzzleForward))
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	const float DeltaTime = static_cast<float>(Now - LastAimUpdateTime);
	LastAimUpdateTime = Now;
	
	if (Now >= AimPoseReadyTime)
	{
		if (!bAimReferenceCaptured)
		{
			// AO 블렌드가 끝난 첫 갱신에서 조준 자세의 실제 총열 선으로 기준점을 다시 잡는다.
			// 공격 시작 순간에는 AO 가 꺼져 있어 이동 자세(총을 내린 Jog 등)의 총구가 기준이 되기 때문이다.
			// 이번 조준점은 이전 기준점으로 계산된 값이므로 이 프레임에는 보정하지 않는다.
			Enemy->InitializeAimReference(CurrentTraceStart, MuzzleForward);
			bAimReferenceCaptured = true;
		}
		else
		{
			Enemy->UpdateAimFeedback(CurrentTraceStart, MuzzleForward);
		}
	}

	// 조준은 애니메이션으로 움직이는 총구가 아니라 AO 포즈와 같은 고정 기준점에서 계산한다.
	// 총구 기준이면 근접 시 총구가 플레이어 옆·뒤로 지나가 방향이 뒤집히고, 총을 돌릴수록 목표 방향도 같이 움직인다.
	const float ReferenceYaw = (PlayerAimLocation - Enemy->GetActorLocation()).Rotation().Yaw;
	const FVector AimOrigin = Enemy->GetAimReferenceLocation(ReferenceYaw);

	// 근접 시 조준점을 A→플레이어 방향(피치 포함) 그대로 MinAimDistance 까지 연장해 총구 앞에 둔다.
	// 방향을 유지해야 총열 선이 플레이어 조준 부위를 계속 지난다.
	const FVector ToPlayer = PlayerAimLocation - AimOrigin;
	FRotator AimDirectionRotation = ToPlayer.IsNearlyZero() ? Enemy->GetActorRotation() : ToPlayer.Rotation();
	// 회피 등으로 조준 부위가 크게 낮아져도 총이 바닥을 향하지 않게 피치만 제한한다.
	AimDirectionRotation.Pitch = FMath::Clamp(AimDirectionRotation.Pitch, -Enemy->MaxAimPitch, Enemy->MaxAimPitch);
	const FVector AimPoint = AimOrigin + AimDirectionRotation.Vector() * FMath::Max(ToPlayer.Size(), Enemy->MinAimDistance);

	const FVector ToAimPoint = AimPoint - AimOrigin;
	const FRotator DesiredRotation = ToAimPoint.IsNearlyZero() ? MuzzleForward.Rotation() : ToAimPoint.Rotation();
	FRotator AimRotation = CurrentAimDirection.Rotation();

	// 경고 중일때는 플레이어 정확히 추적, 사격 시에는 느린 추적
	if (!bWarningFinished || CurrentAimDirection.IsNearlyZero())
	{
		AimRotation = DesiredRotation;
	}
	else if (Enemy->AimTurnSpeedDeg > 0.f)
	{
		AimRotation = FMath::RInterpConstantTo(AimRotation, DesiredRotation, DeltaTime, Enemy->AimTurnSpeedDeg);
	}

	CurrentAimDirection = AimRotation.Vector();

	// 다음 갱신의 UpdateAimFeedback 이 총열과 비교할 논리 조준점 (기준점에서 뻗은 논리 조준선 위)
	Enemy->AimTargetWorldLocation = AimOrigin + CurrentAimDirection * ToAimPoint.Size();

	// DesiredRotation 과 PoseRotation 이 같은 기준점, 같은 조준점을 쓰므로 TrackingError 는 느린 추적 지연만 담는다.
	const FRotator PoseRotation = Enemy->GetAimPoseRotation(AimPoint, ReferenceYaw);
	const FRotator TrackingError = (AimRotation - DesiredRotation).GetNormalized();
	Enemy->AimWorldRotation = (PoseRotation + TrackingError).GetNormalized();
	Enemy->UpdateAimOffset();

	// 레이저와 사격은 화면에 보이는 실제 총열 방향을 따른다.
	LaserDirection = MuzzleForward;

	if (!IsValid(ActiveLaserComponent)) return;

	// LaserLength 업데이트
	const FVector TraceEnd = CurrentTraceStart + LaserDirection * Enemy->FireRange;
	FHitResult Hit;
	const bool bHit = TraceCombatLine(*Enemy, TraceEnd, Hit);
	LaserLength = bHit ? FVector::Distance(CurrentTraceStart, Hit.ImpactPoint) : Enemy->FireRange;
	
	// 플레이어 캡슐은 몸보다 커서 레이저가 얼굴 앞 허공에서 끝난다. 표시 길이만 조준 부위 깊이까지 늘린다.
	if (bHit && Hit.GetActor() == TargetPlayer.Get())
	{
		const float AimDepth = FVector::DotProduct(PlayerAimLocation - CurrentTraceStart, LaserDirection);
		LaserLength = FMath::Max(LaserLength, AimDepth);
	}
	
	UpdateLaserNiagaraVariable();
}

// 렌더 프레임마다 에임과 레이저 갱신. 게임 시간 간격 타이머는 고주사율이나 월드 감속 중에 갱신을 건너뛰어 레이저 잔상이 생긴다.
void UTerGA_RifleWalkerAttack::TickLaserUpdate()
{
	UpdateAimAndLaser();
	CheckAimLineOfSight();
	if (IsActive())
	{
		LaserUpdateTimerHandle = GetWorld()->GetTimerManager().SetTimerForNextTick(this, &ThisClass::TickLaserUpdate);
	}
}

// 사격 시작
void UTerGA_RifleWalkerAttack::BeginBurst()
{
	if (!IsActive() || bPausedByLightReaction) return;

	ATerRifleWalkerCharacter* Enemy = ActiveEnemy.Get();
	if (!IsValid(Enemy) || !TargetPlayer.IsValid() || !IsValid(Enemy->AIController))
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}

	// 경고 -> 사격 상태 전환
	if (!bWarningFinished)
	{
		UpdateAimAndLaser();
		if (!IsActive()) return;

		bWarningFinished = true;
		UpdateLaserNiagaraVariable();
	}
	
	// 벽에 막힌 경우 Repositioning
	FVector AimLocation = FVector::ZeroVector;
	FVector MuzzleLocation = Enemy->GetMuzzleLocation();
	Enemy->GetPlayerAimLocation(AimLocation);
	if (AimLocation == FVector::ZeroVector || MuzzleLocation == FVector::ZeroVector)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}
	if (IsAimLineBlockedBeforePlayer(*Enemy, *TargetPlayer))
	{
		BeginAimReposition();
		return;
	}

	AimRepositionAttempts = 0;

	Enemy->AIController->CancelCombatMovement();
	AttackPhase = EAttackPhase::WaitingForBurst;

	if (Enemy->BurstStartDelay > 0.f)
	{
		GetWorld()->GetTimerManager().SetTimer(AttackPhaseTimerHandle, this, &ThisClass::FireOnce, Enemy->BurstStartDelay, false);
		return;
	}

	FireOnce();
}

void UTerGA_RifleWalkerAttack::HandleReactionFinished(FTerCombatReactionResult Result)
{
	if (!IsActive() || !bPausedByLightReaction) return;

	FTimerManager& TimerManager = GetWorld()->GetTimerManager();
	TimerManager.ClearTimer(ResumeAfterReactionTimerHandle);
	ResumeAfterReactionTimerHandle = TimerManager.SetTimerForNextTick(this, &ThisClass::ResumeAfterLightReaction);
}

// 사선에서 아군 Walker를 통과한 뒤 플레이어에게 피해를 준다.
void UTerGA_RifleWalkerAttack::TraceFire()
{
	ATerRifleWalkerCharacter* Enemy = ActiveEnemy.Get();
	ATerCharacter* Player = TargetPlayer.Get();
	if (!IsValid(Enemy) || !IsValid(Player) || !IsValid(Enemy->AIController))
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}

	const FVector TraceEnd = CurrentTraceStart + LaserDirection * Enemy->FireRange;
	FHitResult Hit;
	if (!TraceCombatLine(*Enemy, TraceEnd, Hit)) return;
	
	AActor* HitActor = Hit.GetActor();
	if (HitActor == Player)
	{
		static const FName RifleShotHitId(TEXT("RifleShot"));

		FTerCombatHitDispatchParams Params;
		Params.SourceAbilitySystem = GetAbilitySystemComponentFromActorInfo();
		Params.SourceObject = this;
		Params.Target = HitActor;
		Params.HitResult = Hit;
		Params.HitId = RifleShotHitId;
		Params.AttackDirection = LaserDirection;
		Params.FixedDamage = Damage;
		Params.PoiseDamage = PoiseDamage;
		Params.bCanBeGuarded = true;
		Params.ReactionStage = TerCombatGameplayTags::Reaction_Light;

		FTerCombatHitDispatcher::Dispatch(Params);
	}
}
