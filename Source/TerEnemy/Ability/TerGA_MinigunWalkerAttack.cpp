#include "TerGA_MinigunWalkerAttack.h"
#include "Animation/AnimInstance.h"
#include "Character/TerCharacter.h"
#include "Character/TerMinigunWalkerCharacter.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Combat/TerEnemyCombatComponent.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Common/TerEnemyNativeGameplayTags.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Controller/TerWalkerAIController.h"
#include "AbilitySystemComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "Sound/TerSoundSubsystem.h"
#include "TimerManager.h"

namespace TerMinigunAttackPrivate
{
	constexpr float TurnBlendOutTime = 0.25f;  // Turn 몽타주 블렌드 아웃
	constexpr double AimPoseBlendInTime = 0.2;
	constexpr double VisibilityCheckInterval = 0.1;  // 시야 트레이스 간격(LoseTargetDelay 판단용)
}

UTerGA_MinigunWalkerAttack::UTerGA_MinigunWalkerAttack()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;

	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Reacting);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Dead);

	FGameplayTagContainer Tags = GetAssetTags();
	Tags.AddTag(TerEnemyNativeGameplayTags::Ability_MinigunWalkerAttack);
	SetAssetTags(Tags);
}

void UTerGA_MinigunWalkerAttack::SetAttackDamage(float InDamage, float InPoiseDamage)
{
	Damage = InDamage;
	PoiseDamage = InPoiseDamage;
}

void UTerGA_MinigunWalkerAttack::AbortAttackGA()
{
	if (!IsActive()) return;
	// 상태 전환에 따른 취소는 현재 상태가 처리하므로 완료 이벤트를 보내지 않는다.
	bSendCompletionEvent = false;
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}

void UTerGA_MinigunWalkerAttack::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	bPausedByHitReaction = false;
	bSendCompletionEvent = true;
	bStepTurning = false;
	FacingTurnCount = 0;
	EndEvent = FGameplayTag();
	HiddenStartTime = -1.0;
	bTargetVisible = true;
	NextVisibilityCheckTime = 0.0;

	// 총은 캐릭터가 인식하는 동안 들고 있다. 다 들지 않았으면 쏘지 않는다.
	ATerMinigunWalkerCharacter* Enemy = Cast<ATerMinigunWalkerCharacter>(GetAvatarActorFromActorInfo());
	if (!IsValid(Enemy) || !IsValid(Enemy->TargetPlayer) || !IsValid(Enemy->AIController) || !Enemy->IsWeaponReady())
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ActiveEnemy = Enemy;
	TargetPlayer = Enemy->TargetPlayer;
	Enemy->CombatComponent->OnReactionFinished.AddUniqueDynamic(this, &ThisClass::HandleReactionFinished);

	// 든 자세에서 총열부터 돌린다. 회전 루프 소리는 바로 내고, 첫 탄은 예열(SpinUpSoundLength) 뒤에 나간다.
	Enemy->SetBarrelSpinTarget(1.f);
	Phase = ETerMinigunAttackPhase::SpinUp;
	const double Now = GetWorld()->GetTimeSeconds();
	LastTickTime = Now;
	const double SoundDuration = Enemy->GetSpinUpSoundDuration();
	Enemy->PlaySpinUpSound();
	SpinSoundEndTime = Now + (SoundDuration > 0.0 ? SoundDuration : Enemy->SpinUpTime);

	ScheduleTick();
}

void UTerGA_MinigunWalkerAttack::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (!IsActive()) return;

	bPausedByHitReaction = false;

	if (ATerMinigunWalkerCharacter* Enemy = ActiveEnemy.Get())
	{
		Enemy->CombatComponent->OnReactionFinished.RemoveDynamic(this, &ThisClass::HandleReactionFinished);

		// 취소될 때 사격용 Turn 몽타주가 아직 재생 중이면(다른 몽타주로 끊기지 않았으면) 함께 멈춘다.
		// 사격 시간이 끝나 멈출 때는 Turn 을 끝까지 돈다(총은 든 채 캐릭터의 추적이 이어받는다).
		UAnimInstance* AnimInstance = Enemy->GetMesh() ? Enemy->GetMesh()->GetAnimInstance() : nullptr;
		if (AnimInstance && bWasCancelled && bStepTurning && !Enemy->bTurnMontageEnded)
		{
			AnimInstance->Montage_Stop(TerMinigunAttackPrivate::TurnBlendOutTime, AnimInstance->GetCurrentActiveMontage());
		}
		bStepTurning = false;

		// 총은 내리지 않는다(인식 중 자세는 캐릭터가 맡는다). 사격 루프 소리는 SetFiring(false) 가 끊는다.
		Enemy->SetFiring(false);
		// 피격(경직·사망·밀치기)으로 끊기면 정지 소리(SpinDown)·과열 소리 없이 회전 소리만 끈다.
		const bool bInterruptedByHit = Enemy->CombatComponent->IsReacting() || Enemy->CombatComponent->IsDead() || Enemy->IsCancellingAttackForShove();
		Enemy->SetBarrelSpinTarget(0.f, !bInterruptedByHit);
		// 쏘다가 멈추면 총열 정지 소리와 함께 과열 소리를 낸다.
		if (Phase == ETerMinigunAttackPhase::Firing && !bInterruptedByHit)
		{
			if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(Enemy))
			{
				FVector MuzzleStart;
				FVector MuzzleDirection;
				const FVector Location = Enemy->GetMuzzleRay(MuzzleStart, MuzzleDirection) ? MuzzleStart : Enemy->GetActorLocation();
				Sound->PlayAtLocation(TerEnemyNativeGameplayTags::Sound_Enemy_MinigunWalker_Overheat, Location, Enemy);
			}
		}
		Enemy->CombatComponent->NotifyAttackEnd();
		// 다음 사격까지 쉬는 시간의 기준(사격 위치 잡기에서 FireRestTime 을 기다린다)
		Enemy->LastAttackEndTime = GetWorld()->GetTimeSeconds();

		// 피격·사망이 상태를 넘겨받는 경우 이벤트를 보내지 않는다.
		const bool bReactionOwnsState = Enemy->CombatComponent->IsReacting() || Enemy->CombatComponent->IsDead();
		if (IsValid(Enemy->AIController) && !bReactionOwnsState && bSendCompletionEvent)
		{
			const FGameplayTag EventTag = EndEvent.IsValid() ? EndEvent
				: bWasCancelled ? TerEnemyNativeGameplayTags::Enemy_AttackFailed : TerEnemyNativeGameplayTags::Enemy_AttackFinished;
			Enemy->AIController->SendAIEvent(EventTag);
		}
	}

	ActiveEnemy.Reset();
	TargetPlayer.Reset();

	FTimerManager& TimerManager = GetWorld()->GetTimerManager();
	TimerManager.ClearTimer(TickTimerHandle);
	TimerManager.ClearTimer(ResumeAfterReactionTimerHandle);

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

// 렌더 프레임마다 갱신한다. 약한 경직 일시정지 중에는 갱신하지 않는다(ResumeAfterHitReaction 이 다시 시작한다).
void UTerGA_MinigunWalkerAttack::ScheduleTick()
{
	if (!IsActive() || bPausedByHitReaction) return;
	TickTimerHandle = GetWorld()->GetTimerManager().SetTimerForNextTick(this, &ThisClass::TickAttack);
}

void UTerGA_MinigunWalkerAttack::TickAttack()
{
	if (!IsActive()) return;

	ATerMinigunWalkerCharacter* Enemy = ActiveEnemy.Get();
	if (!IsValid(Enemy) || !TargetPlayer.IsValid() || Enemy->TargetPlayer != TargetPlayer.Get())
	{
		FinishWithEvent(TerEnemyNativeGameplayTags::Enemy_TargetLost);
		return;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	const float DeltaTime = static_cast<float>(Now - LastTickTime);
	LastTickTime = Now;

	// 약한 경직 중에는 쏘지 않고 조준만 유지한다. 갱신은 ResumeAfterHitReaction 이 다시 시작한다.
	if (bPausedByHitReaction) return;

	if (!Enemy->GetPlayerAimLocation(PlayerAimLocation) || Enemy->bPlayerDead)
	{
		FinishWithEvent(TerEnemyNativeGameplayTags::Enemy_TargetLost);
		return;
	}

	// 가려진 채 LoseTargetDelay 가 지나면 멈춘다. 그동안은 마지막 조준점 근처로 계속 쏜다.
	// 시야 트레이스는 VisibilityCheckInterval 마다 한 번만 하고, 그 사이에는 마지막 결과를 쓴다.
	if (Now >= NextVisibilityCheckTime)
	{
		bTargetVisible = Enemy->CanSeeTarget();
		NextVisibilityCheckTime = Now + TerMinigunAttackPrivate::VisibilityCheckInterval;
	}
	if (!bTargetVisible)
	{
		if (HiddenStartTime < 0.0) HiddenStartTime = Now;
		if (Now - HiddenStartTime >= Enemy->LoseTargetDelay)
		{
			FinishWithEvent(TerEnemyNativeGameplayTags::Enemy_TargetLost);
			return;
		}
	}
	else
	{
		HiddenStartTime = -1.0;
	}

	if (Phase == ETerMinigunAttackPhase::SpinUp)
	{
		// 예열 중 조준 AO 는 플레이어를 따라간다. 플레이어가 정면 밖이면 하체 Turn 으로 몸을 먼저 돌리고(한 번),
		// 예열이 끝나면 쏜다. 캐릭터의 추적 Turn 이 돌고 있으면 끝나길 기다린다.
		Enemy->TrackAimToPlayer();
		if (!Enemy->IsTrackTurning() && !UpdateFacingTurn(*Enemy) && Now >= SpinSoundEndTime)
		{
			BeginShooting(*Enemy);
		}
		ScheduleTick();
		return;
	}

	// ---- 사격
	UpdateAimPoint(*Enemy, DeltaTime);
	ApplyAim(*Enemy, DeltaTime);
	UpdateFiringTurn(*Enemy);

	ShotAccumulator += DeltaTime * Enemy->ShotsPerSecond;
	while (ShotAccumulator >= 1.f)
	{
		ShotAccumulator -= 1.f;
		FireOnce(*Enemy);
	}

	// 사격 시간이 끝나면 멈추고 자리를 옮긴다(StateTree).
	if (Now - FiringStartTime >= Enemy->FireDuration)
	{
		FinishWithEvent(TerEnemyNativeGameplayTags::Enemy_MinigunHeatVent);
		return;
	}

	ScheduleTick();
}

bool UTerGA_MinigunWalkerAttack::UpdateFacingTurn(ATerMinigunWalkerCharacter& Enemy)
{
	if (bStepTurning)
	{
		if (!Enemy.bTurnMontageEnded) return true;
		bStepTurning = false;
		++FacingTurnCount;
	}

	// 사격 전 정면 맞추기 Turn 은 한 번만 한다. 플레이어가 계속 돌아도 그 뒤에는 바로 쏘며,
	// 사격 중 따라가기(조준 AO ±90 + FiringTurnStartYaw 를 넘으면 하체 Turn)가 이어서 쫓는다.
	if (FacingTurnCount >= 1) return false;

	// 플레이어가 몸 정면에서 FireStartFacingYaw 를 넘으면 하체 Turn(조준 자세 Turn, GetTurnMontageData)으로 돈다.
	const float PlayerYaw = (PlayerAimLocation - Enemy.GetActorLocation()).Rotation().Yaw;
	const float DeltaYaw = FMath::FindDeltaAngleDegrees(Enemy.GetActorRotation().Yaw, PlayerYaw);
	if (FMath::Abs(DeltaYaw) > Enemy.FireStartFacingYaw && Enemy.StartDrivenTurn(PlayerYaw))
	{
		bStepTurning = true;
		return true;
	}
	return false;
}

// 사격 시작. 조준 AO 는 이미 켜져 플레이어를 따라가고 있다. 조준점은 총구가 가리키는 곳(플레이어 거리)에서
// WalkInDuration 동안 플레이어로 다가온다. 조준 기준점은 캐릭터가 총을 다 든 순간 잡아 두었다.
void UTerGA_MinigunWalkerAttack::BeginShooting(ATerMinigunWalkerCharacter& Enemy)
{
	Phase = ETerMinigunAttackPhase::Firing;
	const double Now = GetWorld()->GetTimeSeconds();
	FiringStartTime = Now;
	AimPoseReadyTime = Now;

	FVector MuzzleStart;
	FVector MuzzleDirection;
	WalkInStart = Enemy.GetMuzzleRay(MuzzleStart, MuzzleDirection)
		? MuzzleStart + MuzzleDirection * FVector::Dist(MuzzleStart, PlayerAimLocation)
		: PlayerAimLocation;
	AimPoint = WalkInStart;

	Enemy.SetFiring(true);
	ShotAccumulator = 1.f; // 첫 탄은 바로
}

void UTerGA_MinigunWalkerAttack::UpdateAimPoint(ATerMinigunWalkerCharacter& Enemy, float DeltaTime)
{
	const float WalkInAlpha = static_cast<float>((GetWorld()->GetTimeSeconds() - FiringStartTime) / Enemy.WalkInDuration);
	if (WalkInAlpha < 1.f)
	{
		// 사격 시작 때 총구가 가리키던 곳에서 플레이어 쪽으로 다가온다(플레이어가 움직이면 그 위치로).
		AimPoint = FMath::Lerp(WalkInStart, PlayerAimLocation, FMath::SmoothStep(0.f, 1.f, WalkInAlpha));
		return;
	}

	// 다가온 뒤에는 최대 각속도로 플레이어를 따라간다.
	const FVector Origin = Enemy.GetAimReferenceLocation((PlayerAimLocation - Enemy.GetActorLocation()).Rotation().Yaw);
	const FRotator Current = (AimPoint - Origin).Rotation();
	const FRotator Desired = (PlayerAimLocation - Origin).Rotation();
	const float YawDelta = FMath::FindDeltaAngleDegrees(Current.Yaw, Desired.Yaw);
	const float PitchDelta = FMath::FindDeltaAngleDegrees(Current.Pitch, Desired.Pitch);
	const float MaxYaw = Enemy.TrackYawSpeed * DeltaTime;
	const float MaxPitch = Enemy.TrackPitchSpeed * DeltaTime;
	const FRotator Next(Current.Pitch + FMath::Clamp(PitchDelta, -MaxPitch, MaxPitch), Current.Yaw + FMath::Clamp(YawDelta, -MaxYaw, MaxYaw), 0.f);
	AimPoint = Origin + Next.Vector() * FVector::Dist(PlayerAimLocation, Origin);
}

void UTerGA_MinigunWalkerAttack::ApplyAim(ATerMinigunWalkerCharacter& Enemy, float DeltaTime)
{
	FVector MuzzleStart;
	FVector MuzzleForward;
	// 조준 기준점은 캐릭터가 총을 다 든 순간 잡는다. 여기서는 총열 오차만 보정값에 쌓는다
	// (Turn 몽타주 중·피격 뒤 AO 가 다시 들어오는 중에는 총 자세가 사격 자세와 달라 쌓지 않는다).
	// 총이 아직 목표 쪽으로 도는 중(IsAimSettling)이면 그 차이는 총열 오차가 아니므로 쌓지 않는다.
	if (!bStepTurning && !Enemy.IsAimSettling() && Enemy.GetMuzzleRay(MuzzleStart, MuzzleForward) && GetWorld()->GetTimeSeconds() >= AimPoseReadyTime)
	{
		Enemy.UpdateAimFeedback(MuzzleStart, MuzzleForward, DeltaTime);
	}

	const float ReferenceYaw = (AimPoint - Enemy.GetActorLocation()).Rotation().Yaw;
	const FVector AimOrigin = Enemy.GetAimReferenceLocation(ReferenceYaw);
	const FVector ToAim = AimPoint - AimOrigin;
	// 근접 시 조준점을 기준점→조준점 방향 그대로 MinAimDistance 까지 밀어 총구 앞에 둔다.
	const FVector PosePoint = ToAim.IsNearlyZero() ? AimPoint : AimOrigin + ToAim.GetSafeNormal() * FMath::Max(ToAim.Size(), Enemy.MinAimDistance);

	// 목표만 정한다. AnimBP 값(AimWorldRotation·ContinuousAimYaw)은 다음 프레임 애님 갱신 직전에 컨트롤러가
	// 그 프레임 몸 방향으로 계산하고, 목표가 크게 바뀌면 각속도 제한으로 잇는다(UpdateAnimAim).
	Enemy.AimTargetWorldLocation = AimPoint;
	Enemy.AimTargetRotation = Enemy.GetAimPoseRotation(PosePoint, ReferenceYaw);
}

// 사격 중: 몸은 두고 AO 로 따라가다가, 조준이 몸 정면에서 FiringTurnStartYaw 를 넘으면
// 하체 Turn 몽타주로 몸을 그 순간의 조준 방향까지 돌린다(StartDrivenTurn: 몽타주 회전 곡선대로 애님 갱신 전에 몸을 돌림).
// 도는 동안 AO 가 같은 프레임 몸 방향으로 차이를 메운다.
void UTerGA_MinigunWalkerAttack::UpdateFiringTurn(ATerMinigunWalkerCharacter& Enemy)
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (bStepTurning)
	{
		if (!Enemy.bTurnMontageEnded) return;
		bStepTurning = false;
		// 몽타주가 빠지며 사격 자세로 돌아오는 동안 총열 오차를 보정값에 쌓지 않는다.
		AimPoseReadyTime = FMath::Max(AimPoseReadyTime, Now + TerMinigunAttackPrivate::TurnBlendOutTime);
		return;
	}

	// 피격 뒤 AO 가 다시 들어오는 중·Turn 이 빠지는 중에는 돌지 않는다.
	if (Now < AimPoseReadyTime) return;

	const float TargetYaw = Enemy.AimTargetRotation.Yaw;
	if (FMath::Abs(FMath::FindDeltaAngleDegrees(Enemy.GetActorRotation().Yaw, TargetYaw)) < Enemy.FiringTurnStartYaw) return;
	if (Enemy.StartDrivenTurn(TargetYaw)) bStepTurning = true;
}

// 탄 하나. 총구에서 논리 조준점으로, 작은 원뿔 퍼짐.
void UTerGA_MinigunWalkerAttack::FireOnce(ATerMinigunWalkerCharacter& Enemy)
{
	FVector MuzzleStart;
	FVector MuzzleForward;
	if (!Enemy.GetMuzzleRay(MuzzleStart, MuzzleForward)) return;

	// 총알은 실제 총열 방향(Muzzle 소켓 +X)으로 나간다. 조준점은 AO 가 총열을 그쪽으로 돌리는 데 쓰인다(총열 오차 보정 포함).
	const FVector ShotDirection = FMath::VRandCone(MuzzleForward, FMath::DegreesToRadians(Enemy.ShotSpreadAngle));
	const FVector TraceEnd = MuzzleStart + ShotDirection * Enemy.FireTraceLength;

	// 판정은 총열 뿌리(총열 뼈)에서 시작한다. 총열이 플레이어 몸에 겹쳐(총구가 플레이어 안·뒤에 있음) 있어도 맞는다.
	// 총구에서 시작하면 겹친 플레이어는 선의 시작점 안쪽이라 맞지 않았다. 자기 Walker 는 TraceCombatLine 이 건너뛴다.
	const float BarrelLength = Enemy.GetBarrelLength();
	const FVector TraceStart = MuzzleStart - ShotDirection * BarrelLength;

	FHitResult Hit;
	const bool bHit = Enemy.TraceCombatLine(TraceStart, TraceEnd, Hit);
	if (bHit)
	{
		if (ATerCharacter* HitPlayer = Cast<ATerCharacter>(Hit.GetActor()))
		{
			static const FName MinigunShotHitId(TEXT("MinigunShot"));
			FTerCombatHitDispatchParams Params;
			Params.SourceAbilitySystem = GetAbilitySystemComponentFromActorInfo();
			Params.SourceObject = this;
			Params.Target = HitPlayer;
			Params.HitResult = Hit;
			Params.HitId = MinigunShotHitId;
			Params.AttackDirection = ShotDirection;
			Params.FixedDamage = Damage;
			Params.PoiseDamage = PoiseDamage;
			Params.bCanBeGuarded = true;
			Params.ReactionStage = TerCombatGameplayTags::Reaction_Light;

			// 약한 넉백: 피격 반응(약)은 그대로 두고, 맞은 플레이어를 탄이 날아온 수평 방향으로 살짝 민다.
			// 가드 중에도 민다. 퍼펙트 가드·회피 무적이면 밀지 않는다(맞기 전 상태로 판단). 사망하면 밀지 않는다.
			const UAbilitySystemComponent* PlayerAbilitySystem = HitPlayer->GetAbilitySystemComponent();
			const bool bProtected = PlayerAbilitySystem && (PlayerAbilitySystem->HasMatchingGameplayTag(TerCombatGameplayTags::State_PerfectGuard)
				|| PlayerAbilitySystem->HasMatchingGameplayTag(TerCombatGameplayTags::State_DodgeInvulnerable));
			const bool bLanded = FTerCombatHitDispatcher::Dispatch(Params);
			const bool bDead = PlayerAbilitySystem && PlayerAbilitySystem->HasMatchingGameplayTag(TerCombatGameplayTags::State_Dead);
			if (bLanded && !bProtected && !bDead && Enemy.ShotKnockbackSpeed > 0.f && Enemy.ShotKnockbackHoldTime > 0.f)
			{
				const FVector PushDirection = ShotDirection.GetSafeNormal2D();
				if (UCharacterMovementComponent* PlayerMovement = HitPlayer->GetCharacterMovement(); PlayerMovement && !PushDirection.IsNearlyZero())
				{
					// 속도를 한 번 더하면 지면 마찰·제동·입력 조정에 바로 지워져 거의 밀리지 않는다.
					// 가산형 루트모션 소스로, 맞을 때마다 ShotKnockbackHoldTime 동안 ShotKnockbackSpeed 로 민다(맞는 동안 계속 갱신).
					// 플레이어 이동 입력은 그대로 살아 있고 그 위에 밀림이 더해진다.
					static const FName ShotKnockbackName(TEXT("MinigunShotKnockback"));
					PlayerMovement->RemoveRootMotionSource(ShotKnockbackName);
					const TSharedPtr<FRootMotionSource_ConstantForce> Push = MakeShared<FRootMotionSource_ConstantForce>();
					Push->InstanceName = ShotKnockbackName;
					Push->AccumulateMode = ERootMotionAccumulateMode::Additive;
					Push->Priority = 5;
					Push->Force = PushDirection * Enemy.ShotKnockbackSpeed;
					Push->Duration = Enemy.ShotKnockbackHoldTime;
					Push->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::MaintainLastRootMotionVelocity;
					PlayerMovement->ApplyRootMotionSource(Push);
				}
			}
		}
	}

	// 맞은 곳이 총구보다 뒤(총열과 겹친 플레이어)면 탄 궤적이 뒤로 그려지지 않게 총구 앞 짧은 궤적만 그린다.
	const bool bHitBehindMuzzle = bHit && FVector::DotProduct(Hit.ImpactPoint - MuzzleStart, ShotDirection) <= 0.f;
	if (bHitBehindMuzzle)
	{
		Enemy.PlayShotVFX(MuzzleStart, MuzzleStart + ShotDirection * 100.f, ShotDirection, FHitResult{});
	}
	else
	{
		Enemy.PlayShotVFX(MuzzleStart, TraceEnd, ShotDirection, bHit ? Hit : FHitResult{});
	}
	// 사격 소리는 탄마다 내지 않고 사격하는 동안 루프로 낸다(캐릭터 SetFiring).
}

FGameplayTag UTerGA_MinigunWalkerAttack::ResolveEndEvent(FGameplayTag InEndEvent) const
{
	const ATerMinigunWalkerCharacter* Enemy = ActiveEnemy.Get();
	const bool bTargetLost = !IsValid(Enemy) || !TargetPlayer.IsValid() || Enemy->TargetPlayer != TargetPlayer.Get();
	return bTargetLost ? FGameplayTag(TerEnemyNativeGameplayTags::Enemy_TargetLost) : InEndEvent;
}

void UTerGA_MinigunWalkerAttack::FinishWithEvent(FGameplayTag InEndEvent)
{
	if (!IsActive()) return;
	EndEvent = InEndEvent;
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

// 예열·사격 중 약한 경직은 사격을 유지한다.
bool UTerGA_MinigunWalkerAttack::CanPauseForHitReaction() const
{
	return IsActive();
}

void UTerGA_MinigunWalkerAttack::PauseForHitReaction()
{
	if (!IsActive() || bPausedByHitReaction) return;
	bPausedByHitReaction = true;
}

void UTerGA_MinigunWalkerAttack::HandleReactionFinished(FTerCombatReactionResult Result)
{
	if (!IsActive() || !bPausedByHitReaction) return;

	FTimerManager& TimerManager = GetWorld()->GetTimerManager();
	TimerManager.ClearTimer(ResumeAfterReactionTimerHandle);
	ResumeAfterReactionTimerHandle = TimerManager.SetTimerForNextTick(this, &ThisClass::ResumeAfterHitReaction);
}

// 피격 모션이 끝나면 멈췄던 자리부터 다시 쏜다.
void UTerGA_MinigunWalkerAttack::ResumeAfterHitReaction()
{
	if (!IsActive() || !bPausedByHitReaction) return;

	ATerMinigunWalkerCharacter* Enemy = ActiveEnemy.Get();
	if (!IsValid(Enemy) || Enemy->CombatComponent->IsDead())
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}
	// 같은 프레임에 새 피격으로 교체됐으면 아직 재개하지 않는다.
	if (Enemy->CombatComponent->IsReacting()) return;

	bPausedByHitReaction = false;
	LastTickTime = GetWorld()->GetTimeSeconds();
	// 넉백이 공격 종료까지 미뤄 둔 루트모션을 되돌린다.
	Enemy->CombatComponent->NotifyAttackEnd();
	// 피격 중 꺼졌던 AO 가 다시 블렌드되는 동안 총열 오차를 보정값에 쌓지 않는다.
	AimPoseReadyTime = FMath::Max(AimPoseReadyTime, LastTickTime + TerMinigunAttackPrivate::AimPoseBlendInTime);
	// 일시정지 동안 멈췄던 갱신을 다시 시작한다(남아 있을지 모를 예약은 지워 한 프레임에 두 번 돌지 않게).
	GetWorld()->GetTimerManager().ClearTimer(TickTimerHandle);
	ScheduleTick();
}
