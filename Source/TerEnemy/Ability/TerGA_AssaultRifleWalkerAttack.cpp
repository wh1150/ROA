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
#include "Components/CapsuleComponent.h"

namespace TerAssaultRifleShot
{
	int32 RollBurstShotCount(int32 Minimum, int32 Maximum)
	{
		const int32 MinShots = FMath::Max(1, Minimum);
		const int32 MaxShots = FMath::Max(MinShots, Maximum);
		return MinShots == MaxShots ? MinShots : FMath::RandRange(MinShots, MaxShots);
	}
	// 사격 방향에 수직이고 월드 위쪽에 맞춘 평면 축
	void GetShotPlaneAxes(const FVector& Direction, FVector& OutRight, FVector& OutUp)
	{
		OutRight = FVector::CrossProduct(Direction, FVector::UpVector).GetSafeNormal();
		if (OutRight.IsNearlyZero()) OutRight = FVector::CrossProduct(Direction, FVector::ForwardVector).GetSafeNormal();
		OutUp = FVector::CrossProduct(OutRight, Direction);
	}

	// 명중 탄 목표: 조준 뼈 기준 반경 HitSpreadRadius 원 안
	FVector GetHitTargetPoint(const ATerAssaultRifleWalkerCharacter& Enemy, const FVector& MuzzleStart, const FVector& AimLocation)
	{
		FVector Right;
		FVector Up;
		GetShotPlaneAxes((AimLocation - MuzzleStart).GetSafeNormal(), Right, Up);
		const FVector2D Offset = FMath::RandPointInCircle(Enemy.HitSpreadRadius);
		return AimLocation + Right * Offset.X + Up * Offset.Y;
	}

	// 빗나간 탄 목표: 총구에서 본 플레이어 캡슐 윤곽 바깥 띠 안
	FVector GetMissTargetPoint(const ATerAssaultRifleWalkerCharacter& Enemy, const ATerCharacter& Player, const FVector& MuzzleStart, float SpreadRadius)
	{
		const UCapsuleComponent* Capsule = Player.GetCapsuleComponent();
		const FVector Center = Capsule->GetComponentLocation();
		const float Radius = Capsule->GetScaledCapsuleRadius();
		const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();

		FVector Right;
		FVector Up;
		GetShotPlaneAxes((Center - MuzzleStart).GetSafeNormal(), Right, Up);

		// 캡슐은 볼록하므로 방향 (Cos, Sin)으로 가장 멀리 뻗는 거리(Support)보다 멀면 반드시 윤곽 바깥이다.
		const float Angle = FMath::FRandRange(0.f, UE_TWO_PI);
		const float Cos = FMath::Cos(Angle);
		const float Sin = FMath::Sin(Angle);
		const float Support = Radius + FMath::Abs(Sin) * FMath::Max(HalfHeight - Radius, 0.f);
		const float Distance = Support + Enemy.MissMargin + FMath::FRandRange(0.f, SpreadRadius);
		return Center + Right * (Cos * Distance) + Up * (Sin * Distance);
	}
}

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

void UTerGA_AssaultRifleWalkerAttack::AbortForSightLoss()
{
	if (!IsActive()) return;

	// Strafe 중이면 남은 시간을 저장한다. Strafe가 끝난 뒤(사격 단계)면 타이머가 없어 저장하지 않는다.
	ATerAssaultRifleWalkerCharacter* Enemy = ActiveEnemy.Get();
	const float Remaining = GetWorld()->GetTimerManager().GetTimerRemaining(StrafeEndTimerHandle);
	if (IsValid(Enemy) && Remaining > 0.f) Enemy->SavedStrafeRemaining = Remaining;

	AbortAttackGA(true);
}

bool UTerGA_AssaultRifleWalkerAttack::CanGrantFireOrderNow() const
{
	return IsActive() && !bPausedByHitReaction && FireOrder.FireType == ETerARFireType::None
		&& GetWorld()->GetTimerManager().TimerExists(StrafeEndTimerHandle);
}

bool UTerGA_AssaultRifleWalkerAttack::GrantFireOrderNow()
{
	if (!CanGrantFireOrderNow()) return false;

	ATerAssaultRifleWalkerCharacter* Enemy = ActiveEnemy.Get();
	UTerARSquadSubsystem* SquadSubsystem = IsValid(Enemy) ? Enemy->GetARSquadSubsystem() : nullptr;
	if (!SquadSubsystem) return false;

	// Strafe 종료 처리가 집중 / 필중 사격만 이어받으므로 그 외 지시는 받지 않는다.
	const FTerARFireOrder NewOrder = SquadSubsystem->RequestFireOrder(Enemy);
	if (NewOrder.FireType != ETerARFireType::Focused && NewOrder.FireType != ETerARFireType::Perfect) return false;

	FireOrder = NewOrder;
	ShotsPerBurst = PrecisionShotsPerBurst;
	GetWorld()->GetTimerManager().ClearTimer(StrafeEndTimerHandle);
	StopStrafeAndSelectNextTask();
	return true;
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
	ShotsPerBurst = TerAssaultRifleShot::RollBurstShotCount(MinShotsPerBurst, MaxShotsPerBurst);
	PrecisionShotsPerBurst = TerAssaultRifleShot::RollBurstShotCount(MinPrecisionShotsPerBurst, MaxPrecisionShotsPerBurst);
	FireOrder = FTerARFireOrder();
	PlayerHitCount = 0;
	bPausedByHitReaction = false;
	bSendCompletionEvent = true;
	bPerfectBurstDodged = false;
	bFireWarningActive = false;
	bRestartFireWarningAfterReaction = false;
	bRepositionRequested = false;
	AimWaitDeadline = 0.0;
	HiddenTargetDeadline = 0.0;
	Enemy->CombatComponent->OnReactionRequested.AddUniqueDynamic(this, &ThisClass::HandleReaction);
	Enemy->CombatComponent->OnReactionFinished.AddUniqueDynamic(this, &ThisClass::HandleReactionFinished);
	
	// 시야를 잃어 중단된 Strafe가 있으면 남은 시간만큼만 이어서 한다.
	float StrafeDuration = Enemy->SavedStrafeRemaining > 0.f
		? Enemy->SavedStrafeRemaining
		: FMath::FRandRange(Enemy->MinStrafeDuration, Enemy->MaxStrafeDuration);
	Enemy->SavedStrafeRemaining = -1.f;
	if (StrafeDuration <= 0.f || !Controller->StartAttackStrafe())
	{
		AbortAttackGA(true);
		return;
	}
	
	FTimerManager& TimerManager = GetWorld()->GetTimerManager();
	TimerManager.SetTimer(StrafeEndTimerHandle, this, &ThisClass::StopStrafeAndSelectNextTask, StrafeDuration, false);
	
	// 사격 종류 선택
	if (UTerARSquadSubsystem* SquadSubsystem = Enemy->GetARSquadSubsystem())
	{
		FireOrder = SquadSubsystem->RequestFireOrder(Enemy);
	}
	// 서브 시스템 얻기 실패한 경우 방어 처리.
	else FireOrder = { ETerARFireType::Normal, 1.f };
	if (FireOrder.FireType == ETerARFireType::Focused || FireOrder.FireType == ETerARFireType::Perfect)
	{
		ShotsPerBurst = PrecisionShotsPerBurst;
	}

	// 정책이 Strafe 상한을 지정하면 그만큼만 이동하고 사격으로 넘어간다. 상한이 없으면(기본) 그대로 둔다.
	if (FireOrder.MaxStrafeDuration >= 0.f && StrafeDuration > FireOrder.MaxStrafeDuration)
	{
		StrafeDuration = FMath::Max(FireOrder.MaxStrafeDuration, 0.01f);
		TimerManager.SetTimer(StrafeEndTimerHandle, this, &ThisClass::StopStrafeAndSelectNextTask, StrafeDuration, false);
	}

	if (FireOrder.FireType == ETerARFireType::Normal)
	{
		// 짧은 Strafe에서도 최소 절반은 이동한 뒤 격발한다. 격발 시점은 유지하고 그 직전에 경고를 시작한다.
		const float FirstShotDelay = StrafeDuration - FMath::Min(BurstLeadTime, StrafeDuration * 0.5f);
		TimerManager.SetTimer(BurstTimerHandle, this, &ThisClass::StartFireWarning, FMath::Max(FirstShotDelay - FireWarningDuration, 0.01f), false);
	}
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
	else if (FireOrder.FireType == ETerARFireType::Perfect) PlaySitDown();
	else if (FireOrder.FireType == ETerARFireType::None) FinishAttack();
}

void UTerGA_AssaultRifleWalkerAttack::FireOnce()
{
	if (!IsActive() || bPausedByHitReaction) return;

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
	if (WaitWhileTargetHidden(&ThisClass::FireOnce)) return;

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
		if (FireOrder.Accuracy >= 1.f) bPerfectBurstDodged = bWarningDodged;
	}

	// 명중 판정 1) 정책 판정: 주문 명중률 × 거리·이동 속도 배수. 명중률 1.0(필중)은 사격 종류와 상관없이 거리/이동 속도 보정을 받지 않는다.
	float PolicyAccuracy = FireOrder.Accuracy;
	if (FireOrder.Accuracy < 1.f)
	{
		const double Distance = FVector::Dist(MuzzleStart, AimLocation);
		const double PlayerSpeed = Player->GetVelocity().Size2D();
		const double DistanceMultiplier = FMath::GetMappedRangeValueClamped(Enemy->BulletSpreadDistanceRange, Enemy->AccuracyDistanceMultiplierRange, Distance);
		const double SpeedMultiplier = FMath::GetMappedRangeValueClamped(Enemy->BulletSpreadPlayerSpeedRange, Enemy->AccuracyPlayerSpeedMultiplierRange, PlayerSpeed);
		PolicyAccuracy *= static_cast<float>(DistanceMultiplier * SpeedMultiplier);
	}

	// 정책이 최대 명중 수 차단/막판 따라잡기로 최종 결정하고, 이 결과를 정책의 명중으로 기록한다.
	UTerARSquadSubsystem* SquadSubsystem = Enemy->GetARSquadSubsystem();
	const bool bRolledHit = FMath::FRand() < PolicyAccuracy;
	const bool bPolicyHit = SquadSubsystem ? SquadSubsystem->ResolveShot(Enemy, bRolledHit) : bRolledHit;

	// 명중 판정 2) 체력 판정: 정책보다 우선하며 필중에도 적용된다. 여기서 빗나간 탄은 정책에는 명중으로 남는다.
	const bool bAccuracyHit = bPolicyHit && FMath::FRand() < Enemy->GetAccuracyPlayerHealthMultiplier();

	// 명중이면 조준 뼈 주변, 빗나가면 플레이어 캡슐 윤곽 바깥을 목표로 쏜다.
	const float MissSpreadRadius = FireOrder.FireType == ETerARFireType::Normal ? Enemy->NormalBulletSpreadRadius : Enemy->FocusedBulletSpreadRadius;
	const FVector TargetPoint = bAccuracyHit
		? TerAssaultRifleShot::GetHitTargetPoint(*Enemy, MuzzleStart, AimLocation)
		: TerAssaultRifleShot::GetMissTargetPoint(*Enemy, *Player, MuzzleStart, MissSpreadRadius);
	ShotDirection = (TargetPoint - MuzzleStart).GetSafeNormal(UE_SMALL_NUMBER, MuzzleDirection);
	const FVector TraceEnd = MuzzleStart + ShotDirection * Enemy->FireRange;

	FHitResult Hit;
	bool bHit = false;
	bool bHitPlayer = false;
	if (bAccuracyHit)
	{
		bHit = Enemy->TraceCombatLine(MuzzleStart, TraceEnd, Hit);

		// 명중 판정이어도 플레이어 앞의 엄폐물에 막히면 빗나감
		const bool bBlockedByCover = bHit && Hit.GetActor() != Player && Hit.Distance < FVector::Dist(MuzzleStart, TargetPoint);
		bHitPlayer = !bBlockedByCover;
		if (bHitPlayer && (!bHit || Hit.GetActor() != Player))
		{
			// 플레이어 충돌 형상 틈으로 빠진 경우 목표 지점을 피격 위치로 쓴다.
			Hit = FHitResult(Player, nullptr, TargetPoint, -ShotDirection);
			Hit.bBlockingHit = true;
			Hit.TraceStart = MuzzleStart;
			Hit.TraceEnd = TraceEnd;
			bHit = true;
		}
	}
	else
	{
		// 캡슐 밖으로 나온 팔·무기에 맞지 않도록 플레이어는 무시한다.
		bHit = Enemy->TraceCombatLine(MuzzleStart, TraceEnd, Hit, Player);
	}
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
	const bool bPerfectHitPlayer = bHitPlayer && FireOrder.Accuracy >= 1.f;
	const bool bSkipPlayerHit = bPerfectHitPlayer && bPerfectBurstDodged;
	const UTerPlayerCombatComponent* PlayerCombat = bPerfectHitPlayer && !bSkipPlayerHit ? Player->GetPlayerCombatComponent() : nullptr;
	const bool bDodgedThisShot = PlayerCombat && PlayerCombat->IsDodgeInvulnerable();

	FHitResult ShotVFXHit = bHit ? Hit : FHitResult{};
	if (bSkipPlayerHit || bDodgedThisShot)
	{
		FHitResult PassThroughHit;
		const bool bHitBehindPlayer = Enemy->TraceCombatLine(MuzzleStart, TraceEnd, PassThroughHit, Player);
		ShotVFXHit = bHitBehindPlayer ? PassThroughHit : FHitResult{};
	}

	Enemy->PlayShotVFX(MuzzleStart, TraceEnd, ShotDirection, ShotVFXHit);
	Enemy->BreakBreakablesAlongShot(MuzzleStart, ShotVFXHit.bBlockingHit ? ShotVFXHit.ImpactPoint : TraceEnd);
	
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
	
	bool bCountedHit = false;
	if (bHitPlayer && !bSkipPlayerHit)
    {
        if (bDodgedThisShot) bPerfectBurstDodged = true;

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
		Params.ReactionStage = TerCombatGameplayTags::Reaction_Medium;
		
		// 실제 명중 횟수 카운트. 플레이어 회피 아닌 경우 명중 처리한다.
		const UTerPlayerCombatComponent* TargetCombat = Player->GetPlayerCombatComponent();
		const bool bDodging = TargetCombat && TargetCombat->IsDodgeInvulnerable();
		Params.ReflectableShot = Enemy->MakeReflectableShot(Params.PoiseDamage, Params.HitResult);
		bCountedHit = FTerCombatHitDispatcher::Dispatch(Params) && !bDodging;
		if (bCountedHit) ++PlayerHitCount;
	}

	// 체력 판정까지 통과한 탄이 엄폐물·회피로 맞지 않았으면 정책의 명중에서 뺀다.
	if (bAccuracyHit && !bCountedHit && SquadSubsystem) SquadSubsystem->RevokeHit(Enemy);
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

// 앉은 상태로 전환 -> 애님 종료 후 StartPerfectFire 호출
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
	if (!IsActive() || bPausedByHitReaction || Montage != ActivePostureMontage.Get()) return;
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
	if (!IsActive() || bPausedByHitReaction || Montage != ActivePostureMontage.Get()) return;
	if (bInterrupted || !IsValid(Enemy))
	{
		FinishAttack();
		return;
	}
	Enemy->bStanding = true;
}

void UTerGA_AssaultRifleWalkerAttack::OnSitDownMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	if (!IsActive() || bPausedByHitReaction || Montage != ActivePostureMontage.Get()) return;
	ActivePostureMontage = nullptr;
	if (bInterrupted) FinishAttack();
	else StartPerfectFire();
}

void UTerGA_AssaultRifleWalkerAttack::OnStandUpMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	if (!IsActive() || bPausedByHitReaction || Montage != ActivePostureMontage.Get()) return;
	ActivePostureMontage = nullptr;
	FinishAttack();
}

void UTerGA_AssaultRifleWalkerAttack::OnStandingFireMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	if (!IsActive() || bPausedByHitReaction || Montage != ActivePostureMontage.Get()) return;

	ActivePostureMontage = nullptr;
	FinishAttack();
}

// 경고 VFX 재생 후 FireWarningDuration 뒤 첫 발 격발. 일반 / 집중 / 필중 사격 공통
void UTerGA_AssaultRifleWalkerAttack::StartFireWarning()
{
	if (!IsActive() || bPausedByHitReaction || TryRepositionPerfectFire()) return;

	ATerAssaultRifleWalkerCharacter* Enemy = ActiveEnemy.Get();
	if (!IsValid(Enemy) || (FireOrder.FireType == ETerARFireType::Perfect && Enemy->bStanding))
	{
		FinishAttack();
		return;
	}
	// 가려진 플레이어에게는 경고를 켜지 않는다.
	if (WaitWhileTargetHidden(&ThisClass::StartFireWarning)) return;

	bPerfectBurstDodged = false;
	bFireWarningActive = true;
	Enemy->BeginFireWarning(TargetPlayer.Get());
	GetWorld()->GetTimerManager().SetTimer(BurstTimerHandle, this, &ThisClass::FireOnce, FireWarningDuration, false);
}

bool UTerGA_AssaultRifleWalkerAttack::WaitWhileTargetHidden(void (UTerGA_AssaultRifleWalkerAttack::*Retry)())
{
	ATerAssaultRifleWalkerCharacter* Enemy = ActiveEnemy.Get();
	// 일반 사격은 Strafe 중 시야 확인(1초 허용)으로 처리하므로 여기서 다루지 않는다.
	const bool bStationaryFire = FireOrder.FireType == ETerARFireType::Focused || FireOrder.FireType == ETerARFireType::Perfect;
	if (!bStationaryFire || !IsValid(Enemy) || Enemy->IsAimTargetVisible())
	{
		HiddenTargetDeadline = 0.0;
		return false;
	}

	FTimerManager& TimerManager = GetWorld()->GetTimerManager();
	const double Now = GetWorld()->GetTimeSeconds();
	if (HiddenTargetDeadline == 0.0) HiddenTargetDeadline = Now + 0.5;
	if (Now < HiddenTargetDeadline)
	{
		TimerManager.SetTimer(BurstTimerHandle, this, Retry, 0.05f, false);
		return true;
	}

	HiddenTargetDeadline = 0.0;
	// 집중 사격은 서 있으므로 바로 끝낸다. 경고는 EndAbility 에서 꺼진다.
	if (FireOrder.FireType == ETerARFireType::Focused)
	{
		FinishAttack();
		return true;
	}

	// 필중 사격은 경고를 끄고 일어서기 몽타주 후 공격을 끝낸다. 일어서는 중 피격되면 재개 시 공격을 끝낸다.
	TimerManager.ClearTimer(BurstTimerHandle);
	if (bFireWarningActive)
	{
		Enemy->EndFireWarning();
		bFireWarningActive = false;
	}
	bRepositionRequested = true;
	PlayStandUp();
	return true;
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

void UTerGA_AssaultRifleWalkerAttack::PauseForHitReaction()
{
	if (!IsActive() || bPausedByHitReaction) return;

	bPausedByHitReaction = true;
	AimWaitDeadline = 0.0;
	HiddenTargetDeadline = 0.0;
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
	if (!IsActive() || bPausedByHitReaction || FireOrder.FireType != ETerARFireType::Perfect
		|| ShotsFired > 0 || IsValid(ActivePostureMontage)) return false;

	ATerAssaultRifleWalkerCharacter* Enemy = ActiveEnemy.Get();
	if (!IsValid(Enemy) || Enemy->bStanding || !TargetPlayer.IsValid()
		|| Enemy->TargetPlayer != TargetPlayer.Get()) return false;

	const float RawYaw = FMath::FindDeltaAngleDegrees(Enemy->GetActorRotation().Yaw, Enemy->AimWorldRotation.Yaw);
	if (FMath::Abs(RawYaw) <= 120.f) return false;

	GetWorld()->GetTimerManager().ClearTimer(BurstTimerHandle);
	Enemy->EndFireWarning();
	bFireWarningActive = false;
	bRepositionRequested = true;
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
	if (!IsActive() || !bPausedByHitReaction) return;

	FTimerManager& TimerManager = GetWorld()->GetTimerManager();
	TimerManager.ClearTimer(ResumeAfterReactionTimerHandle);
	ResumeAfterReactionTimerHandle = TimerManager.SetTimerForNextTick(this, &ThisClass::ResumeAfterHitReaction);
}

void UTerGA_AssaultRifleWalkerAttack::ResumeAfterHitReaction()
{
	if (!IsActive() || !bPausedByHitReaction) return;

	ATerAssaultRifleWalkerCharacter* Enemy = ActiveEnemy.Get();
	ATerAssaultRifleWalkerAIController* Controller = IsValid(Enemy) ? Cast<ATerAssaultRifleWalkerAIController>(Enemy->AIController) : nullptr;
	if (!IsValid(Controller) || !TargetPlayer.IsValid() || Enemy->TargetPlayer != TargetPlayer.Get()
		|| Enemy->bPlayerDead || Enemy->CombatComponent->IsDead())
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}
	if (Enemy->CombatComponent->IsReacting()) return;

	bPausedByHitReaction = false;
	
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
		if (ShotsFired > 0 || bRepositionRequested)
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
