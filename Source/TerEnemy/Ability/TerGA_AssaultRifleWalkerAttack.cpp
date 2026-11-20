#include "TerGA_AssaultRifleWalkerAttack.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Character/TerAssaultRifleWalkerCharacter.h"
#include "Character/TerCharacter.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Combat/TerEnemyCombatComponent.h"
#include "Common/TerEnemyNativeGameplayTags.h"
#include "Components/SkeletalMeshComponent.h"
#include "Controller/TerAssaultRifleWalkerAIController.h"
#include "Engine/World.h"
#include "Physics/TerPhysics.h"
#include "Sound/TerSoundSubsystem.h"
#include "TimerManager.h"
#include "Combat/Component/TerPlayerCombatComponent.h"
#include "Squad/ARSquad/TerARSquadSubsystem.h"

UTerGA_AssaultRifleWalkerAttack::UTerGA_AssaultRifleWalkerAttack()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Reacting);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Dead);

	FGameplayTagContainer Tags = GetAssetTags();
	Tags.AddTag(TerEnemyNativeGameplayTags::Ability_AssaultRifleWalkerAttack);
	SetAssetTags(Tags);
}

void UTerGA_AssaultRifleWalkerAttack::SetAttackDamage(float InDamage, float InPoiseDamage)
{
	Damage = InDamage;
	PoiseDamage = InPoiseDamage;
}

void UTerGA_AssaultRifleWalkerAttack::AbortAttackGA(bool bNotifyStateTree)
{
	if (!IsActive()) return;

	bSendCompletionEvent = bNotifyStateTree;
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}

void UTerGA_AssaultRifleWalkerAttack::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	ATerAssaultRifleWalkerCharacter* Enemy = Cast<ATerAssaultRifleWalkerCharacter>(GetAvatarActorFromActorInfo());
	ATerAssaultRifleWalkerAIController* Controller = IsValid(Enemy) ? Cast<ATerAssaultRifleWalkerAIController>(Enemy->AIController) : nullptr;
	if (!IsValid(Controller) || !IsValid(Enemy->TargetPlayer) || Enemy->bPlayerDead)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ActiveEnemy = Enemy;
	TargetPlayer = Enemy->TargetPlayer;
	EnemyAnimInstance = Enemy->GetMesh()->GetAnimInstance();
	ShotsFired = 0;
	FireOrder = FTerARFireOrder();
	PlayerHitCount = 0;
	bPausedByLightReaction = false;
	bSendCompletionEvent = true;
	bPerfectBurstDodged = false;
	bFireWarningActive = false;
	bRestartFireWarningAfterReaction = false;
	AimWaitDeadline = 0.0;
	Enemy->CombatComponent->OnReactionRequested.AddUniqueDynamic(this, &ThisClass::HandleReaction);
	Enemy->CombatComponent->OnReactionFinished.AddUniqueDynamic(this, &ThisClass::HandleReactionFinished);
	
	const float StrafeDuration = FMath::FRandRange(Enemy->MinStrafeDuration, Enemy->MaxStrafeDuration);
	if (StrafeDuration <= 0.f || !Controller->StartAttackStrafe())
	{
		AbortAttackGA(true);
		return;
	}
	
	FTimerManager& TimerManager = GetWorld()->GetTimerManager();
	TimerManager.SetTimer(StrafeEndTimerHandle, this, &ThisClass::StopStrafeAndSelectNextTask, StrafeDuration, false);
	
	if (Enemy->bRetryPerfectFire)
	{
		Enemy->bRetryPerfectFire = false;
		FireOrder = { true, ETerARFireType::Perfect, 1.f };
		return;
	}
	
	// 사격 종류 선택
	if (UTerARSquadSubsystem* SquadSubsystem = Enemy->GetARSquadSubsystem())
	{
		FireOrder = SquadSubsystem->RequestFireOrder(Enemy);
	}
	if (FireOrder.FireType == ETerARFireType::Perfect || FireOrder.FireType == ETerARFireType::Focused) return;

	// 짧은 Strafe에서도 최소 절반은 이동한 뒤 격발한다. 격발 시점은 유지하고 그 직전에 경고를 시작한다.
	FireOrder.FireType = ETerARFireType::Normal;
	const float FirstShotDelay = StrafeDuration - FMath::Min(BurstLeadTime, StrafeDuration * 0.5f);
	TimerManager.SetTimer(BurstTimerHandle, this, &ThisClass::StartFireWarning, FMath::Max(FirstShotDelay - FireWarningDuration, 0.01f), false);
}

void UTerGA_AssaultRifleWalkerAttack::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (!IsActive()) return;

	FTimerManager& TimerManager = GetWorld()->GetTimerManager();
	TimerManager.ClearTimer(BurstTimerHandle);
	TimerManager.ClearTimer(StrafeEndTimerHandle);
	TimerManager.ClearTimer(ResumeAfterReactionTimerHandle);

	ATerAssaultRifleWalkerCharacter* Enemy = ActiveEnemy.Get();
	if (IsValid(Enemy))
	{
		Enemy->bStanding = true;
		Enemy->CombatComponent->OnReactionRequested.RemoveDynamic(this, &ThisClass::HandleReaction);
		Enemy->CombatComponent->OnReactionFinished.RemoveDynamic(this, &ThisClass::HandleReactionFinished);
		if (IsValid(Enemy->AIController)) Enemy->AIController->CancelCombatMovement();
		
		StopPostureMontage();
		Enemy->EndFireWarning();
		
		Enemy->CombatComponent->NotifyAttackEnd();
		const bool bReactionOwnsState = Enemy->CombatComponent->IsReacting() || Enemy->CombatComponent->IsDead() || Enemy->bPlayerDead;
		if (bSendCompletionEvent && IsValid(Enemy->AIController) && !bReactionOwnsState)
		{
			Enemy->AIController->SendAIEvent(TerEnemyNativeGameplayTags::Enemy_AttackFinished);
		}
		
		// 사격 결과 보고
		if (UTerARSquadSubsystem* SquadSubsystem = Enemy->GetARSquadSubsystem())
		{
			FTerARFireResult ARFireResult = { !bWasCancelled && ShotsFired == ShotsPerBurst, FireOrder.FireType, PlayerHitCount };
			SquadSubsystem->ReportFireResult(Enemy, ARFireResult);
		}
	}

	ActiveEnemy.Reset();
	TargetPlayer.Reset();
	ActivePostureMontage = nullptr;
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UTerGA_AssaultRifleWalkerAttack::StartFocusedFire()
{
	ATerAssaultRifleWalkerCharacter* Enemy = ActiveEnemy.Get();
	if (!IsValid(Enemy))
	{
		FinishAttack();
		return;
	}
		
	// 격발 시점은 유지하고 그 직전에 경고를 시작한다.
	FTimerManager& TimerManager = GetWorld()->GetTimerManager();
	TimerManager.SetTimer(BurstTimerHandle, this, &ThisClass::StartFireWarning, FMath::Max(Enemy->FocusedFireDelay - FireWarningDuration, 0.01f), false);
}

// SitDown을 마치면 호출됨. PerfectFireDelay 만큼 대기 후 격발
void UTerGA_AssaultRifleWalkerAttack::StartPerfectFire()
{
	ATerAssaultRifleWalkerCharacter* Enemy = ActiveEnemy.Get();
	if (!IsValid(Enemy))
	{
		FinishAttack();
		return;
	}
	
	FTimerManager& TimerManager = GetWorld()->GetTimerManager();
	TimerManager.SetTimer(BurstTimerHandle, this, &ThisClass::StartFireWarning, Enemy->PerfectFireDelay, false);
}

// Strafe 종료하고 일반 / 집중 / 필중 사격에 따라 행동 실행
void UTerGA_AssaultRifleWalkerAttack::StopStrafeAndSelectNextTask()
{
	ATerAssaultRifleWalkerCharacter* Enemy = ActiveEnemy.Get();
	if (IsValid(Enemy))
	{
		if (IsValid(Enemy->AIController)) Enemy->AIController->CancelCombatMovement();
	}
	
	// Normal 사격은 FireOnce에서 마지막 사격 후 종료처리됨.
	if (FireOrder.FireType == ETerARFireType::Focused) StartFocusedFire();
	else if (FireOrder.FireType == ETerARFireType::Perfect)
	{
		// 앉은 상태로 전환 -> 애님 종료 후 StartPerfectFire 호출
		PlaySitDown();
	}
}

void UTerGA_AssaultRifleWalkerAttack::FireOnce()
{
	if (!IsActive() || bPausedByLightReaction) return;

	ATerAssaultRifleWalkerCharacter* Enemy = ActiveEnemy.Get();
	ATerCharacter* Player = TargetPlayer.Get();
	FVector MuzzleStart;
	FVector MuzzleDirection;
	FVector AimLocation;
	if (!IsValid(Enemy) || !IsValid(Player) || Enemy->TargetPlayer != Player
		|| Enemy->bPlayerDead || !Enemy->GetMuzzleRay(MuzzleStart, MuzzleDirection) || !Enemy->GetPlayerAimLocation(AimLocation))
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}
	
	if (FireOrder.FireType == ETerARFireType::Perfect)
	{
		if (TryRepositionPerfectFire()) return;
		if (Enemy->bStanding)
		{
			FinishAttack();
			return;
		}
	}

	// 총구에서 조준점으로 향하는 방향
	FVector ShotDirection = (AimLocation - MuzzleStart).GetSafeNormal(UE_SMALL_NUMBER, MuzzleDirection);
	constexpr float MaxFireAimError = 20.f;
	if (FVector::DotProduct(MuzzleDirection, ShotDirection) < FMath::Cos(FMath::DegreesToRadians(MaxFireAimError)))
	{
		const double Now = GetWorld()->GetTimeSeconds();
		if (AimWaitDeadline == 0.0) AimWaitDeadline = Now + 0.5;
		if (Now >= AimWaitDeadline)
		{
			AbortAttackGA(true);
			return;
		}

		GetWorld()->GetTimerManager().SetTimer(BurstTimerHandle, this, &ThisClass::FireOnce, 0.05f, false);
		return;
	}
	AimWaitDeadline = 0.0;
	if (ShotsFired == 0)
	{
		bFireWarningActive = false;
		const bool bWarningDodged = Enemy->EndFireWarning(Player);
		if (FireOrder.FireType == ETerARFireType::Perfect) bPerfectBurstDodged = bWarningDodged;
	}
	
	// ShotDirection 방향에 수직인 두 축 DiskX, DistY 생성
	FVector DiskX;
	FVector DiskY;
	ShotDirection.FindBestAxisVectors(DiskX, DiskY);
	
	// 원 내부의 랜덤 지점 offset 뽑기
	float BulletSpreadRadius = 0.f;
	if (FireOrder.FireType == ETerARFireType::Normal) BulletSpreadRadius = Enemy->NormalBulletSpreadRadius;
	else if (FireOrder.FireType == ETerARFireType::Focused) BulletSpreadRadius = Enemy->FocusedBulletSpreadRadius;
	else if (FireOrder.FireType == ETerARFireType::Perfect) BulletSpreadRadius = Enemy->PerfectBulletSpreadRadius;

	const double Distance = FVector::Dist(MuzzleStart, AimLocation);
	const double PlayerSpeed = Player->GetVelocity().Size2D();
	const double DistanceMultiplier = FMath::GetMappedRangeValueClamped(Enemy->BulletSpreadDistanceRange, Enemy->BulletSpreadDistanceMultiplierRange, Distance);
	const double MovementMultiplier = FMath::GetMappedRangeValueClamped(Enemy->BulletSpreadPlayerSpeedRange, Enemy->BulletSpreadPlayerSpeedMultiplierRange, PlayerSpeed);
	
	// 필중 사격 개체는 체력 보정으로 명중률을 낮추지 않는다.
	const float HealthMultiplier = FireOrder.FireType == ETerARFireType::Perfect ? 1.f : Enemy->GetBulletSpreadPlayerHealthMultiplier();
	BulletSpreadRadius = FMath::Max(0.f, BulletSpreadRadius * static_cast<float>(DistanceMultiplier * MovementMultiplier) * HealthMultiplier);

	const FVector2D Offset = FMath::RandPointInCircle(BulletSpreadRadius);
	
	// MuzzleStart으로부터 offset의 x, y에 원판의 축 방향 DiskX, DistY을 곱한 위치를 더해서 원판 상의 지점을 목표로 한다.
	ShotDirection = (AimLocation - MuzzleStart + DiskX * Offset.X + DiskY * Offset.Y).GetSafeNormal(UE_SMALL_NUMBER, MuzzleDirection);
	const FVector TraceEnd = MuzzleStart + ShotDirection * Enemy->FireRange;
	FHitResult Hit;
	const bool bHit = Enemy->TraceCombatLine(MuzzleStart, TraceEnd, Hit);
	const bool bLastShot = ++ShotsFired == ShotsPerBurst;
	
	// 사격 몽타주 재생
	bool bWaitForStandingFireMontageEnd = false;
	UAnimInstance* AnimInstance = EnemyAnimInstance.Get();
	UAnimMontage* Montage = Enemy->GetFireMontage();
	if (IsValid(AnimInstance) && IsValid(Montage))
	{
		const float PlayRate = bLastShot ? 1.f : FMath::Max(1.f, Montage->GetPlayLength() / (Enemy->FireInterval * FMath::Max(Montage->RateScale, SMALL_NUMBER)));
		if (AnimInstance->Montage_Play(Montage, PlayRate, EMontagePlayReturnType::MontageLength, 0.f, false) > 0.f)
		{
			ActivePostureMontage = Montage;
			if (bLastShot && FireOrder.FireType != ETerARFireType::Perfect)
			{
				FOnMontageEnded EndDelegate;
				EndDelegate.BindUObject(this, &ThisClass::OnStandingFireMontageEnded);
				AnimInstance->Montage_SetEndDelegate(EndDelegate, Montage);
				bWaitForStandingFireMontageEnd = true;
			}
		}
	}

	// 필중 사격일 때 플레이어가 저스트 회피 처리를 위해 첫 1발만 Dispatch하고 나머지 총알은 Dispatch 안한다.
	// 나머지 총알은 플레이어를 통과하여 진행하도록 VFX 연출 처리함.
	const bool bHitPlayer = bHit && Hit.GetActor() == Player;
	const bool bPerfectHitPlayer = bHitPlayer && FireOrder.FireType == ETerARFireType::Perfect;
	const bool bSkipPlayerHit = bPerfectHitPlayer && bPerfectBurstDodged;
	const UTerPlayerCombatComponent* PlayerCombat = bPerfectHitPlayer && !bSkipPlayerHit ? Player->GetPlayerCombatComponent() : nullptr;
	const bool bDodgedThisShot = PlayerCombat && PlayerCombat->IsDodgeInvulnerable();
	
	// 명중률 처리
	const bool bAccuracyHit = FMath::FRandRange(0.f, 1.f) <= FireOrder.Accuracy;
	
	FHitResult ShotVFXHit = bHit ? Hit : FHitResult{};
	if (bSkipPlayerHit || bDodgedThisShot || (bHitPlayer && !bAccuracyHit))
	{
		FHitResult PassThroughHit;
		const bool bHitBehindPlayer = Enemy->TraceCombatLine(MuzzleStart, TraceEnd, PassThroughHit, Player);
		ShotVFXHit = bHitBehindPlayer ? PassThroughHit : FHitResult{};
	}

	Enemy->PlayShotVFX(MuzzleStart, TraceEnd, ShotDirection, ShotVFXHit);
	if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(Enemy))
	{
		static const FName SoundSocket(TEXT("weapon_r1"));
		Sound->PlayAtLocation(TerEnemyNativeGameplayTags::Sound_Enemy_AssaultRifleWalker_Fire, Enemy->GetMesh()->GetSocketLocation(SoundSocket), Enemy);
	}

	FTimerManager& TimerManager = GetWorld()->GetTimerManager();
	if (!bLastShot)
	{
		// 다음 격발 예약
		TimerManager.SetTimer(BurstTimerHandle, this, &ThisClass::FireOnce, Enemy->FireInterval, false);
	}
	else if (FireOrder.FireType == ETerARFireType::Perfect)
	{
		// Perfect 사격은 StandUp 몽타주 실행 완료 후 종료 처리
		BurstTimerHandle = TimerManager.SetTimerForNextTick(this, &ThisClass::PlayStandUp);
	}
	else if (!bWaitForStandingFireMontageEnd)
	{
		// Perfect 사격 아닌 경우, Perfect 사격이지만 몽타주 없거나 재생 실패한 경우 종료 예약
		BurstTimerHandle = TimerManager.SetTimerForNextTick(this, &ThisClass::FinishAttack);
	}
	
	if (bHitPlayer && !bSkipPlayerHit)
    {
        if (bDodgedThisShot) bPerfectBurstDodged = true;
		
		// 명중률 처리
		if (!bAccuracyHit) return;
		
		static const FName RifleShotHitId(TEXT("RifleShot"));
		FTerCombatHitDispatchParams Params;
		Params.SourceAbilitySystem = GetAbilitySystemComponentFromActorInfo();
		Params.SourceObject = this;
		Params.Target = Player;
		Params.HitResult = Hit;
		Params.HitId = RifleShotHitId;
		Params.AttackDirection = ShotDirection;
		Params.FixedDamage = Damage;
		Params.PoiseDamage = PoiseDamage;
		Params.bCanBeGuarded = true;
		Params.ReactionStage = TerCombatGameplayTags::Reaction_Light;
		
		// C 정책에서 명중 횟수 카운트. 플레이어 회피 아닌 경우 명중 처리한다.
		const UTerPlayerCombatComponent* TargetCombat = Player->GetPlayerCombatComponent();
		const bool bDodging = TargetCombat && TargetCombat->IsDodgeInvulnerable();
		if (FTerCombatHitDispatcher::Dispatch(Params) && !bDodging) ++PlayerHitCount;
	}
}

bool UTerGA_AssaultRifleWalkerAttack::TraceCombatLine(const ATerAssaultRifleWalkerCharacter& Enemy, const FVector& Start, const FVector& End, FHitResult& OutHit, const AActor* IgnoredActor) const
{
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(AssaultRifleShot), false, &Enemy);
	if (IgnoredActor) QueryParams.AddIgnoredActor(IgnoredActor);
	while (GetWorld()->LineTraceSingleByChannel(OutHit, Start, End, TerTraceChannel::Combat, QueryParams))
	{
		const ATerWalkerCharacter* Walker = Cast<ATerWalkerCharacter>(OutHit.GetActor());
		if (!Walker) return true;

		QueryParams.AddIgnoredActor(Walker);
	}
	return false;
}

void UTerGA_AssaultRifleWalkerAttack::PlaySitDown()
{
	ATerAssaultRifleWalkerCharacter* Enemy = ActiveEnemy.Get();
	if (!IsValid(Enemy))
	{
		FinishAttack();
		return;
	}
	
	UAnimInstance* AnimInstance = EnemyAnimInstance.Get();
	ActivePostureMontage = Enemy->GetSitDownMontage();
	if (IsValid(AnimInstance) && IsValid(ActivePostureMontage))
	{
		if (AnimInstance->Montage_Play(ActivePostureMontage) <= 0.f) 
		{
			FinishAttack();
			return;
		}
		
		FOnMontageBlendingOutStarted BlendingOutDelegate;
		BlendingOutDelegate.BindUObject(this, &ThisClass::OnSitDownMontageBlendingOut);
		AnimInstance->Montage_SetBlendingOutDelegate(BlendingOutDelegate, ActivePostureMontage);

		FOnMontageEnded EndDelegate;
		EndDelegate.BindUObject(this, &ThisClass::OnSitDownMontageEnded);
		AnimInstance->Montage_SetEndDelegate(EndDelegate, ActivePostureMontage);
		
		return;
	}
	
	FinishAttack();
}

void UTerGA_AssaultRifleWalkerAttack::PlayStandUp()
{
	ATerAssaultRifleWalkerCharacter* Enemy = ActiveEnemy.Get();
	if (!IsValid(Enemy)) 
	{
		FinishAttack();
		return;
	}
	
	UAnimInstance* AnimInstance = EnemyAnimInstance.Get();
	ActivePostureMontage = Enemy->GetStandUpMontage();
	if (IsValid(AnimInstance) && IsValid(ActivePostureMontage))
	{
		if (AnimInstance->Montage_Play(ActivePostureMontage) <= 0.f) 
		{
			FinishAttack();
			return;
		}
		
		FOnMontageBlendingOutStarted BlendingOutDelegate;
		BlendingOutDelegate.BindUObject(this, &ThisClass::OnStandUpMontageBlendingOut);
		AnimInstance->Montage_SetBlendingOutDelegate(BlendingOutDelegate, ActivePostureMontage);
		
		FOnMontageEnded EndDelegate;
		EndDelegate.BindUObject(this, &ThisClass::OnStandUpMontageEnded);
		AnimInstance->Montage_SetEndDelegate(EndDelegate, ActivePostureMontage);
		
		return;
	}
	
	FinishAttack();
}

void UTerGA_AssaultRifleWalkerAttack::OnSitDownMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted)
{
	ATerAssaultRifleWalkerCharacter* Enemy = ActiveEnemy.Get();
	if (!IsActive() || bPausedByLightReaction || Montage != ActivePostureMontage.Get()) return;
	if (bInterrupted || !IsValid(Enemy))
	{
		FinishAttack();
		return;
	}
	Enemy->bStanding = false;
}

void UTerGA_AssaultRifleWalkerAttack::OnStandUpMontageBlendingOut(UAnimMontage* Montage, bool bInterrupted)
{
	ATerAssaultRifleWalkerCharacter* Enemy = ActiveEnemy.Get();
	if (!IsActive() || bPausedByLightReaction || Montage != ActivePostureMontage.Get()) return;
	if (bInterrupted || !IsValid(Enemy))
	{
		FinishAttack();
		return;
	}
	Enemy->bStanding = true;
}

void UTerGA_AssaultRifleWalkerAttack::OnSitDownMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	if (!IsActive() || bPausedByLightReaction || Montage != ActivePostureMontage.Get()) return;
	ActivePostureMontage = nullptr;
	if (bInterrupted) FinishAttack();
	else StartPerfectFire();
}

void UTerGA_AssaultRifleWalkerAttack::OnStandUpMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	if (!IsActive() || bPausedByLightReaction || Montage != ActivePostureMontage.Get()) return;
	ActivePostureMontage = nullptr;
	FinishAttack();
}

void UTerGA_AssaultRifleWalkerAttack::OnStandingFireMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	if (!IsActive() || bPausedByLightReaction || Montage != ActivePostureMontage.Get()) return;

	ActivePostureMontage = nullptr;
	FinishAttack();
}

// 경고 VFX 재생 후 FireWarningDuration 뒤 첫 발 격발. 일반 / 집중 / 필중 사격 공통
void UTerGA_AssaultRifleWalkerAttack::StartFireWarning()
{
	if (!IsActive() || bPausedByLightReaction || TryRepositionPerfectFire()) return;

	ATerAssaultRifleWalkerCharacter* Enemy = ActiveEnemy.Get();
	if (!IsValid(Enemy) || (FireOrder.FireType == ETerARFireType::Perfect && Enemy->bStanding))
	{
		FinishAttack();
		return;
	}

	bPerfectBurstDodged = false;
	bFireWarningActive = true;
	Enemy->BeginFireWarning(TargetPlayer.Get());
	GetWorld()->GetTimerManager().SetTimer(BurstTimerHandle, this, &ThisClass::FireOnce, FireWarningDuration, false);
}

// 현재 몽타주 정지
void UTerGA_AssaultRifleWalkerAttack::StopPostureMontage()
{
	UAnimInstance* AnimInstance = EnemyAnimInstance.Get();
	UAnimMontage* Montage = ActivePostureMontage.Get();
	ActivePostureMontage = nullptr;
	if (!IsValid(AnimInstance) || !IsValid(Montage)) return;

	FOnMontageEnded EmptyDelegate;
	AnimInstance->Montage_SetEndDelegate(EmptyDelegate, Montage);
	AnimInstance->Montage_Stop(0.1f, Montage);
}

void UTerGA_AssaultRifleWalkerAttack::FinishAttack()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UTerGA_AssaultRifleWalkerAttack::PauseForLightReaction()
{
	if (!IsActive() || bPausedByLightReaction) return;

	bPausedByLightReaction = true;
	AimWaitDeadline = 0.0;
	FTimerManager& TimerManager = GetWorld()->GetTimerManager();
	bResumeStrafeAfterReaction = TimerManager.TimerExists(StrafeEndTimerHandle);
	TimerManager.PauseTimer(BurstTimerHandle);
	TimerManager.PauseTimer(StrafeEndTimerHandle);

	ATerAssaultRifleWalkerCharacter* Enemy = ActiveEnemy.Get();
	if (!IsValid(Enemy)) return;
	
	if (FireOrder.FireType == ETerARFireType::Perfect && !bResumeStrafeAfterReaction)
	{
		TimerManager.ClearTimer(BurstTimerHandle);
		StopPostureMontage();
		Enemy->EndFireWarning();
		bFireWarningActive = false;
		Enemy->bStanding = true;
	}
	else if (bFireWarningActive)
	{
		// 일반 / 집중 사격 경고 중 피격 시 경고를 끄고, 복귀 후 경고부터 다시 시작한다.
		TimerManager.ClearTimer(BurstTimerHandle);
		Enemy->EndFireWarning();
		bFireWarningActive = false;
		bRestartFireWarningAfterReaction = true;
	}

	if (IsValid(Enemy->AIController)) Enemy->AIController->CancelCombatMovement();
	UAnimInstance* AnimInstance = EnemyAnimInstance.Get();
	if (IsValid(AnimInstance) && IsValid(ActivePostureMontage))
	{
		AnimInstance->Montage_Stop(0.05f, ActivePostureMontage);
	}
}

// perfect 사격 상태일 때 플레이어가 일정 각도 이상 돌아가면 일어선 후 true 리턴
// perfect 사격에 적합하지 않은 상태이거나 플레이어가 일정 각도 이상 돌아가지 않았으면 false 리턴
bool UTerGA_AssaultRifleWalkerAttack::TryRepositionPerfectFire()
{
	if (!IsActive() || bPausedByLightReaction || FireOrder.FireType != ETerARFireType::Perfect
		|| ShotsFired > 0 || IsValid(ActivePostureMontage)) return false;

	ATerAssaultRifleWalkerCharacter* Enemy = ActiveEnemy.Get();
	if (!IsValid(Enemy) || Enemy->bStanding || !TargetPlayer.IsValid()
		|| Enemy->TargetPlayer != TargetPlayer.Get()) return false;

	const float RawYaw = FMath::FindDeltaAngleDegrees(Enemy->GetActorRotation().Yaw, Enemy->AimWorldRotation.Yaw);
	if (FMath::Abs(RawYaw) <= 120.f) return false;

	GetWorld()->GetTimerManager().ClearTimer(BurstTimerHandle);
	Enemy->EndFireWarning();
	bFireWarningActive = false;
	Enemy->bRetryPerfectFire = true;
	PlayStandUp();
	return true;
}

void UTerGA_AssaultRifleWalkerAttack::HandleReaction(FTerCombatReactionResult Result, FVector AttackDirection)
{
	ATerAssaultRifleWalkerCharacter* Enemy = ActiveEnemy.Get();
	if (!IsValid(Enemy)) return;
	Enemy->bStanding = true;
}

void UTerGA_AssaultRifleWalkerAttack::HandleReactionFinished(FTerCombatReactionResult Result)
{
	if (!IsActive() || !bPausedByLightReaction) return;

	FTimerManager& TimerManager = GetWorld()->GetTimerManager();
	TimerManager.ClearTimer(ResumeAfterReactionTimerHandle);
	ResumeAfterReactionTimerHandle = TimerManager.SetTimerForNextTick(this, &ThisClass::ResumeAfterLightReaction);
}

void UTerGA_AssaultRifleWalkerAttack::ResumeAfterLightReaction()
{
	if (!IsActive() || !bPausedByLightReaction) return;

	ATerAssaultRifleWalkerCharacter* Enemy = ActiveEnemy.Get();
	ATerAssaultRifleWalkerAIController* Controller = IsValid(Enemy) ? Cast<ATerAssaultRifleWalkerAIController>(Enemy->AIController) : nullptr;
	if (!IsValid(Controller) || !TargetPlayer.IsValid() || Enemy->TargetPlayer != TargetPlayer.Get()
		|| Enemy->bPlayerDead || Enemy->CombatComponent->IsDead())
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}
	if (Enemy->CombatComponent->IsReacting()) return;

	bPausedByLightReaction = false;
	
	// 마지막 발 직후 피격 시 공격 종료
	if (FireOrder.FireType != ETerARFireType::Perfect && ShotsFired == ShotsPerBurst)
	{
		FinishAttack();
		return;
	}
	
	const bool bResumeStrafe = bResumeStrafeAfterReaction;
	bResumeStrafeAfterReaction = false;

	if (bResumeStrafe)
	{
		if (!Controller->StartAttackStrafe())
		{
			AbortAttackGA(true);
			return;
		}
	}
	else if (FireOrder.FireType == ETerARFireType::Perfect)
	{
		if (ShotsFired > 0 || Enemy->bRetryPerfectFire)
		{
			FinishAttack();
			return;
		}

		PlaySitDown();
		return;
	}

	FTimerManager& TimerManager = GetWorld()->GetTimerManager();
	TimerManager.UnPauseTimer(BurstTimerHandle);
	TimerManager.UnPauseTimer(StrafeEndTimerHandle);

	if (bRestartFireWarningAfterReaction)
	{
		bRestartFireWarningAfterReaction = false;
		StartFireWarning();
	}
}
