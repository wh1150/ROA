#include "TerGA_MinigunWalkerAttack.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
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
	constexpr double RaisePoseTime = 0.8;   // LowToAim 이 끝나 AO 가 조준 자세에 들어가는 시간
	constexpr double AimPoseBlendInTime = 0.2;
	constexpr double LowerTime = 0.6;       // AimToLow 길이
	constexpr float TurnBlendOutTime = 0.25f;  // Turn 몽타주 블렌드 아웃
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
	bPushToOverheat = false;
	bAimReferenceCaptured = false;
	bStepTurning = false;
	FacingTurnCount = 0;
	EndEvent = FGameplayTag();
	HiddenStartTime = -1.0;
	bTargetVisible = true;
	NextVisibilityCheckTime = 0.0;

	ATerMinigunWalkerCharacter* Enemy = Cast<ATerMinigunWalkerCharacter>(GetAvatarActorFromActorInfo());
	if (!IsValid(Enemy) || !IsValid(Enemy->TargetPlayer) || !IsValid(Enemy->AIController) || Enemy->IsOverheatLocked())
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ActiveEnemy = Enemy;
	TargetPlayer = Enemy->TargetPlayer;
	Enemy->CombatComponent->OnReactionFinished.AddUniqueDynamic(this, &ThisClass::HandleReactionFinished);

	// 낮춤 자세에서 총열부터 돌린다.
	Enemy->SetAimStance(false);
	Enemy->SetBarrelSpinTarget(1.f);
	Phase = ETerMinigunAttackPhase::SpinUp;
	const double Now = GetWorld()->GetTimeSeconds();
	LastTickTime = PhaseStartTime = Now;

	// 회전 루프 소리는 총열이 돌기 시작할 때 바로 낸다. 첫 탄은 예열(SpinUpSoundLength) → 뒷걸음(또는 들기) 뒤에 나간다.
	bPlannedBackStep = Enemy->ShouldBackStep();
	const UAnimMontage* BackStep = Enemy->GetBackStepMontage();
	const double PreFire = bPlannedBackStep && BackStep ? BackStep->GetPlayLength() : TerMinigunAttackPrivate::RaisePoseTime;
	const double SoundDuration = Enemy->GetSpinUpSoundDuration();
	SpinSoundEndTime = 0.0;
	Enemy->PlaySpinUpSound();
	if (SoundDuration > 0.0)
	{
		// 예열이 뒷걸음·들기보다 길면 그만큼 낮춤 자세로 기다린다.
		SpinUpWait = FMath::Max(0.0, SoundDuration - PreFire);
		SpinSoundEndTime = Now + SpinUpWait + PreFire;
	}
	else
	{
		SpinUpWait = Enemy->SpinUpTime;
	}

	ScheduleTick();
}

void UTerGA_MinigunWalkerAttack::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (!IsActive()) return;

	bPausedByHitReaction = false;

	if (ATerMinigunWalkerCharacter* Enemy = ActiveEnemy.Get())
	{
		Enemy->CombatComponent->OnReactionFinished.RemoveDynamic(this, &ThisClass::HandleReactionFinished);

		// 사격용 Turn 몽타주·뒷걸음 몽타주가 아직 재생 중이면(다른 몽타주로 끊기지 않았으면) 함께 멈춘다.
		if (UAnimInstance* AnimInstance = Enemy->GetMesh() ? Enemy->GetMesh()->GetAnimInstance() : nullptr)
		{
			if (bStepTurning && !Enemy->bTurnMontageEnded)
			{
				AnimInstance->Montage_Stop(TerMinigunAttackPrivate::TurnBlendOutTime, AnimInstance->GetCurrentActiveMontage());
			}
			if (Phase == ETerMinigunAttackPhase::BackStep && IsValid(Enemy->GetBackStepMontage()))
			{
				AnimInstance->Montage_Stop(TerMinigunAttackPrivate::TurnBlendOutTime, Enemy->GetBackStepMontage());
			}
		}
		bStepTurning = false;

		Enemy->SetFiring(false);
		Enemy->SetAimStance(false);
		// 피격(경직·사망·밀치기)으로 끊기면 정지 소리(SpinDown) 없이 회전 소리만 끈다.
		const bool bInterruptedByHit = Enemy->CombatComponent->IsReacting() || Enemy->CombatComponent->IsDead() || Enemy->IsCancellingAttackForShove();
		if (Phase != ETerMinigunAttackPhase::Overheat) Enemy->SetBarrelSpinTarget(0.f, !bInterruptedByHit);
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
	TimerManager.ClearTimer(LowerTimerHandle);

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

// 렌더 프레임마다 갱신한다.
// 기다리기만 하는 단계(내리는 중·과열 몽타주·약한 경직 일시정지)는 갱신하지 않는다.
// 끝은 각각 LowerTimerHandle·과열 몽타주 끝 델리게이트·ResumeAfterHitReaction 이 맡는다.
void UTerGA_MinigunWalkerAttack::ScheduleTick()
{
	if (!IsActive() || bPausedByHitReaction || Phase == ETerMinigunAttackPhase::Lowering || Phase == ETerMinigunAttackPhase::Overheat) return;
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

	// 과열·내리는 중은 타이머·델리게이트로 끝난다(ScheduleTick 이 갱신을 멈춘다).
	if (Phase == ETerMinigunAttackPhase::Overheat || Phase == ETerMinigunAttackPhase::Lowering) return;
	if (Phase == ETerMinigunAttackPhase::BackStep)
	{
		// 총을 드는 동안은 AO 없이 몸 정면(낮춤 AO 는 조준 자세가 되며 빠진다).
		Enemy->AimTargetRotation = FRotator(0.f, Enemy->GetActorRotation().Yaw, 0.f);
		ScheduleTick();
		return;
	}
	if (Phase == ETerMinigunAttackPhase::Aligning)
	{
		TickAligning(*Enemy);
		ScheduleTick();
		return;
	}
	// 약한 경직 중에는 쏘지 않고 조준만 유지한다. 갱신은 ResumeAfterHitReaction 이 다시 시작한다.
	if (bPausedByHitReaction) return;

	if (!Enemy->GetPlayerAimLocation(PlayerAimLocation) || Enemy->bPlayerDead)
	{
		BeginAligning(TerEnemyNativeGameplayTags::Enemy_TargetLost);
		ScheduleTick();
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
			BeginAligning(TerEnemyNativeGameplayTags::Enemy_TargetLost);
			ScheduleTick();
			return;
		}
	}
	else
	{
		HiddenStartTime = -1.0;
	}

	if (Phase == ETerMinigunAttackPhase::SpinUp)
	{
		// 예열 중 상체는 낮춤 AO 가 플레이어를 따라간다. 총을 들기 전에 낮춤 자세 그대로 Turn 으로 몸을 플레이어에게 돌린다
		// (낮춤 AO 는 도는 동안 줄어 0 이 된다). 정면을 본 뒤에 총을 든다.
		if (!Enemy->IsTrackTurning() && !UpdateFacingTurn(*Enemy) && Now - PhaseStartTime >= SpinUpWait)
		{
			// 총을 들기 직전 항상 뒷걸음한다(뒤에 공간이 없으면 제자리에서 든다).
			if (bPlannedBackStep && Enemy->ShouldBackStep()) BeginBackStep(*Enemy);
			else BeginRaise(*Enemy);
		}
		ScheduleTick();
		return;
	}
	if (Phase == ETerMinigunAttackPhase::Raise)
	{
		Enemy->AimTargetRotation = FRotator(0.f, Enemy->GetActorRotation().Yaw, 0.f);
		if (Now >= RaiseEndTime) BeginFacing(*Enemy);
		ScheduleTick();
		return;
	}
	if (Phase == ETerMinigunAttackPhase::Facing)
	{
		TickFacing(*Enemy, Now);
		ScheduleTick();
		return;
	}

	// ---- 사격
	UpdateAimPoint(*Enemy, DeltaTime);
	ApplyAim(*Enemy, DeltaTime, true);
	UpdateFiringTurn(*Enemy);

	ShotAccumulator += DeltaTime * Enemy->ShotsPerSecond;
	while (ShotAccumulator >= 1.f)
	{
		ShotAccumulator -= 1.f;
		FireOnce(*Enemy);
	}

	// 열: 80% 까지 TimeToVentHeat, 그 뒤 100% 까지 TimeFromVentToOverheat
	const float Threshold = Enemy->HeatVentThreshold;
	const float HeatRate = Enemy->Heat < Threshold ? Threshold / Enemy->TimeToVentHeat : (1.f - Threshold) / Enemy->TimeFromVentToOverheat;
	Enemy->AddHeat(HeatRate * DeltaTime);

	if (Enemy->Heat >= 1.f)
	{
		BeginOverheat(*Enemy);
	}
	else if (Enemy->Heat >= Threshold && !bPushToOverheat)
	{
		// 80%: 플레이어가 가까우면 과열을 감수하고 밀어붙이고, 멀면 멈추고 자리를 옮긴다.
		const float DistanceToPlayer = FVector::Dist2D(Enemy->GetActorLocation(), TargetPlayer->GetActorLocation());
		if (DistanceToPlayer <= Enemy->PushToOverheatRange) bPushToOverheat = true;
		else BeginAligning(TerEnemyNativeGameplayTags::Enemy_MinigunHeatVent);
	}

	ScheduleTick();
}

// 낮춤 → 물러나며 조준 자세로 든다(루트모션). 끝나면 정면 맞추기로 넘어간다.
void UTerGA_MinigunWalkerAttack::BeginBackStep(ATerMinigunWalkerCharacter& Enemy)
{
	UAnimInstance* AnimInstance = Enemy.GetMesh() ? Enemy.GetMesh()->GetAnimInstance() : nullptr;
	UAnimMontage* Montage = Enemy.GetBackStepMontage();
	if (!IsValid(AnimInstance) || !IsValid(Montage) || AnimInstance->Montage_Play(Montage) <= 0.f)
	{
		BeginRaise(Enemy);
		return;
	}

	Phase = ETerMinigunAttackPhase::BackStep;
	PhaseStartTime = GetWorld()->GetTimeSeconds();
	// 몽타주 아래에서 AnimBP 가 미리 조준 자세로 넘어가 있게 한다.
	Enemy.SetAimStance(true);

	FOnMontageEnded EndDelegate;
	EndDelegate.BindUObject(this, &ThisClass::HandleBackStepMontageEnded);
	AnimInstance->Montage_SetEndDelegate(EndDelegate, Montage);
}

void UTerGA_MinigunWalkerAttack::HandleBackStepMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	if (!IsActive() || Phase != ETerMinigunAttackPhase::BackStep) return;
	ATerMinigunWalkerCharacter* Enemy = ActiveEnemy.Get();
	if (!IsValid(Enemy) || bInterrupted)
	{
		FinishWithEvent(TerEnemyNativeGameplayTags::Enemy_AttackFailed);
		return;
	}
	BeginFacing(*Enemy);
}

// 뒤에 공간이 없을 때: 제자리에서 조준 자세로 든다(AnimBP LowToAim). AO 없음.
void UTerGA_MinigunWalkerAttack::BeginRaise(ATerMinigunWalkerCharacter& Enemy)
{
	Phase = ETerMinigunAttackPhase::Raise;
	const double Now = GetWorld()->GetTimeSeconds();
	PhaseStartTime = Now;
	RaiseEndTime = Now + TerMinigunAttackPrivate::RaisePoseTime;
	Enemy.SetAimStance(true);
}

// 총을 다 든 상태. AO 를 켜지 않고 몸을 플레이어에게 돌린 뒤 쏜다.
void UTerGA_MinigunWalkerAttack::BeginFacing(ATerMinigunWalkerCharacter& Enemy)
{
	Phase = ETerMinigunAttackPhase::Facing;
	PhaseStartTime = GetWorld()->GetTimeSeconds();
	Enemy.SetAimStance(true);
	Enemy.bAimOffsetEnabled = false;
}

bool UTerGA_MinigunWalkerAttack::UpdateFacingTurn(ATerMinigunWalkerCharacter& Enemy)
{
	if (bStepTurning)
	{
		if (!Enemy.bTurnMontageEnded) return true;
		bStepTurning = false;
		++FacingTurnCount;
	}

	// 사격 전 정면 맞추기 Turn 은 한 번만 한다. 플레이어가 계속 돌아도 그 뒤에는 바로 총을 들고 쏘며,
	// 사격 중 따라가기(조준 AO ±90 + FiringTurnStartYaw 를 넘으면 하체 Turn)가 이어서 쫓는다.
	if (FacingTurnCount >= 1) return false;

	// 플레이어가 몸 정면에서 FireStartFacingYaw 를 넘으면 돈다.
	// 총을 내린 자세면 낮춤 Turn(전신), 든 자세면 사격 Turn(하체) 몽타주가 쓰인다(GetTurnMontageData).
	if (!Enemy.GetPlayerAimLocation(PlayerAimLocation)) return false;
	const float PlayerYaw = (PlayerAimLocation - Enemy.GetActorLocation()).Rotation().Yaw;
	const float DeltaYaw = FMath::FindDeltaAngleDegrees(Enemy.GetActorRotation().Yaw, PlayerYaw);
	if (FMath::Abs(DeltaYaw) > Enemy.FireStartFacingYaw && Enemy.StartDrivenTurn(PlayerYaw))
	{
		bStepTurning = true;
		return true;
	}
	return false;
}

void UTerGA_MinigunWalkerAttack::TickFacing(ATerMinigunWalkerCharacter& Enemy, double Now)
{
	// AO 없이 상체는 몸 정면. 몸이 돌면 상체도 같이 돈다.
	// 보통 예열 중 낮춤 Turn 으로 이미 정면이다. 예열 중 돌지 않았는데 드는 사이 플레이어가 벗어났으면 여기서 한 번 돈다.
	Enemy.AimTargetRotation = FRotator(0.f, Enemy.GetActorRotation().Yaw, 0.f);
	if (UpdateFacingTurn(Enemy)) return;

	// 첫 탄은 예열(회전 소리 시작 부분)이 끝난 뒤
	if (Now < SpinSoundEndTime) return;
	BeginShooting(Enemy);
}

// 사격 시작. 조준 AO 는 지금 자세(몸 정면, AO 0)에서 켜고, 조준점이 총구가 가리키는 곳에서 플레이어로
// WalkInDuration 동안 다가오며 AO 가 서서히 플레이어를 향한다.
void UTerGA_MinigunWalkerAttack::BeginShooting(ATerMinigunWalkerCharacter& Enemy)
{
	Phase = ETerMinigunAttackPhase::Firing;
	const double Now = GetWorld()->GetTimeSeconds();
	PhaseStartTime = FiringStartTime = Now;
	// 조준 AO 가 다 들어온 뒤부터 총열 오차 보정을 쌓는다.
	AimPoseReadyTime = Now + TerMinigunAttackPrivate::AimPoseBlendInTime;

	// 조준 기준점은 지금(조준 idle, AO 0) 총열로 한 번만 잡는다. 첫 조준점 = 총구가 가리키는 곳(플레이어 거리).
	FVector MuzzleStart;
	FVector MuzzleDirection;
	if (Enemy.GetMuzzleRay(MuzzleStart, MuzzleDirection))
	{
		Enemy.InitializeAimReference(MuzzleStart, MuzzleDirection);
		WalkInStart = MuzzleStart + MuzzleDirection * FVector::Dist(MuzzleStart, PlayerAimLocation);
	}
	else
	{
		WalkInStart = PlayerAimLocation;
	}
	AimPoint = WalkInStart;
	bAimReferenceCaptured = true;

	Enemy.SetFiring(true);
	Enemy.bAimOffsetEnabled = true;
	Enemy.BeginAimSettle(true);
	ShotAccumulator = 1.f; // 첫 탄은 바로
}

// 사격 끝(80%·대상 상실): 쏘기를 멈추고, 상체(AO)가 보던 방향에 하체 Turn 으로 몸을 맞춘다.
// 몸이 상체 방향을 보면 AO 가 0 이 되고, 그 상태에서 AO 를 끄고 총을 내린다(Lowering).
void UTerGA_MinigunWalkerAttack::BeginAligning(FGameplayTag InEndEvent)
{
	ATerMinigunWalkerCharacter* Enemy = ActiveEnemy.Get();
	if (!IsValid(Enemy)) return;

	// 아직 총을 내린 자세(예열 중)면 바로 끝낸다. 총은 들었지만 AO 를 켜기 전이면 바로 내린다.
	if (Phase == ETerMinigunAttackPhase::SpinUp)
	{
		FinishWithEvent(InEndEvent);
		return;
	}
	EndEvent = InEndEvent;
	if (!bAimReferenceCaptured)
	{
		BeginLowering(InEndEvent);
		return;
	}

	Phase = ETerMinigunAttackPhase::Aligning;
	PhaseStartTime = GetWorld()->GetTimeSeconds();
	bAlignTurnStarted = false;
	Enemy->SetFiring(false);
	Enemy->SetBarrelSpinTarget(0.f);
	// 조준 목표는 지금 방향(월드)에 고정하고 피치만 0 으로. 사격 중 Turn 이 돌고 있으면 TickAligning 이 끝나길 기다린다.
	Enemy->AimTargetRotation.Pitch = 0.f;
}

void UTerGA_MinigunWalkerAttack::TickAligning(ATerMinigunWalkerCharacter& Enemy)
{
	Enemy.BeginAimSettle(false);
	Enemy.AimTargetRotation.Pitch = 0.f;

	if (bStepTurning)
	{
		if (!Enemy.bTurnMontageEnded) return;
		bStepTurning = false;
	}

	// 몸이 플레이어 방향에서 EndAlignYaw 를 넘게 벗어나 있으면 하체 Turn 으로 몸을 플레이어 쪽으로 돌린다(한 번).
	// 조준 AO 각도(총이 몸 옆에 달린 만큼의 차이·총열 보정값 포함)를 기준으로 맞추면 몸이 플레이어에서 10~20° 어긋난 채 남아,
	// 걷기 시작할 때 이동 회전이 그 차이를 한 번에 돌렸다. 도는 동안 조준 방향(월드)은 그대로라 AO 가 같은 프레임 몸 방향으로 줄어든다.
	const float ActorYaw = Enemy.GetActorRotation().Yaw;
	if (!bAlignTurnStarted)
	{
		bAlignTurnStarted = true;
		const float AlignYaw = Enemy.GetPlayerAimLocation(PlayerAimLocation)
			? (PlayerAimLocation - Enemy.GetActorLocation()).Rotation().Yaw : Enemy.AimTargetRotation.Yaw;
		if (FMath::Abs(FMath::FindDeltaAngleDegrees(ActorYaw, AlignYaw)) > Enemy.EndAlignYaw && Enemy.StartDrivenTurn(AlignYaw))
		{
			bStepTurning = true;
			return;
		}
	}

	// 남은 각도는 AO 를 천천히 정면으로 되돌린다. AO 가 정면·피치 0 에 닿으면 AO 를 끄고 내린다(겉모습 변화 없음).
	Enemy.AimTargetRotation.Yaw = ActorYaw;
	if (FMath::Abs(Enemy.ContinuousAimYaw) < 1.f && FMath::Abs(Enemy.AimWorldRotation.Pitch) < 1.f)
	{
		BeginLowering(EndEvent);
	}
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

void UTerGA_MinigunWalkerAttack::ApplyAim(ATerMinigunWalkerCharacter& Enemy, float DeltaTime, bool bAccumulateFeedback)
{
	FVector MuzzleStart;
	FVector MuzzleForward;
	// 조준 기준점은 TickAttack 에서 다 든 순간 잡는다. 여기서는 AO 가 다 들어온 뒤 총열 오차만 보정값에 쌓는다
	// (Turn 몽타주 중·내리는 중에는 총 자세가 사격 자세와 달라 쌓지 않는다).
	// 총이 아직 목표 쪽으로 도는 중(IsAimSettling)이면 그 차이는 총열 오차가 아니므로 쌓지 않는다.
	if (bAccumulateFeedback && bAimReferenceCaptured && !bStepTurning && !Enemy.IsAimSettling()
		&& Enemy.GetMuzzleRay(MuzzleStart, MuzzleForward) && GetWorld()->GetTimeSeconds() >= AimPoseReadyTime)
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

	// 총을 들어 올리는 중에는 돌지 않는다.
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
	Enemy.FlashMuzzleLight();
	if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(&Enemy))
	{
		Sound->PlayAtLocation(TerEnemyNativeGameplayTags::Sound_Enemy_MinigunWalker_Fire, MuzzleStart, &Enemy);
	}
}

// 몸이 정면을 보고 AO 가 0 인 상태에서 AO 를 끄고 총을 내린 뒤(AimToLow) 끝난다. 총열은 서서히 멈춘다.
// 내리기 시작하면 낮춤 AO 가 정면(0)에서 다시 플레이어를 따라간다.
void UTerGA_MinigunWalkerAttack::BeginLowering(FGameplayTag InEndEvent)
{
	ATerMinigunWalkerCharacter* Enemy = ActiveEnemy.Get();
	if (!IsValid(Enemy)) return;

	Phase = ETerMinigunAttackPhase::Lowering;
	PhaseStartTime = GetWorld()->GetTimeSeconds();
	EndEvent = InEndEvent;
	Enemy->SetFiring(false);
	Enemy->SetAimStance(false);
	Enemy->SetBarrelSpinTarget(0.f);
	GetWorld()->GetTimerManager().SetTimer(LowerTimerHandle, this, &ThisClass::HandleLowerFinished, static_cast<float>(TerMinigunAttackPrivate::LowerTime), false);
}

void UTerGA_MinigunWalkerAttack::HandleLowerFinished()
{
	if (!IsActive() || Phase != ETerMinigunAttackPhase::Lowering) return;
	FinishWithEvent(ResolveEndEvent(EndEvent));
}

FGameplayTag UTerGA_MinigunWalkerAttack::ResolveEndEvent(FGameplayTag InEndEvent) const
{
	const ATerMinigunWalkerCharacter* Enemy = ActiveEnemy.Get();
	const bool bTargetLost = !IsValid(Enemy) || !TargetPlayer.IsValid() || Enemy->TargetPlayer != TargetPlayer.Get();
	return bTargetLost ? FGameplayTag(TerEnemyNativeGameplayTags::Enemy_TargetLost) : InEndEvent;
}

// 100%: 총열 급정지·증기·과열 몽타주(털림 → 무겁게 내림). 몽타주가 끝나면 끝난다.
void UTerGA_MinigunWalkerAttack::BeginOverheat(ATerMinigunWalkerCharacter& Enemy)
{
	Phase = ETerMinigunAttackPhase::Overheat;
	PhaseStartTime = GetWorld()->GetTimeSeconds();
	EndEvent = TerEnemyNativeGameplayTags::Enemy_MinigunOverheated;

	Enemy.BeginOverheat();
	Enemy.SetAimStance(false);
	// 조준 AO 는 과열 몽타주 동안 유지해 상체가 정면으로 한 번에 돌아가지 않게 한다. 보던 방향(월드)은 그대로 두고 피치만 0 으로.
	// AO 를 켜 둔 동안은 낮춤 추적이 조준 목표를 건드리지 않으므로 한 번만 넣으면 된다.
	// GA 가 끝나면 꺼지고 낮춤 AO 가 같은 yaw 를 이어받는다.
	Enemy.bAimOffsetEnabled = bAimReferenceCaptured;
	Enemy.AimTargetRotation.Pitch = 0.f;

	UAnimInstance* AnimInstance = Enemy.GetMesh() ? Enemy.GetMesh()->GetAnimInstance() : nullptr;
	UAnimMontage* Montage = Enemy.GetOverheatMontage();
	if (IsValid(AnimInstance) && IsValid(Montage) && AnimInstance->Montage_Play(Montage) > 0.f)
	{
		FOnMontageEnded EndDelegate;
		EndDelegate.BindUObject(this, &ThisClass::HandleOverheatMontageEnded);
		AnimInstance->Montage_SetEndDelegate(EndDelegate, Montage);
		return;
	}
	FinishWithEvent(EndEvent);
}

void UTerGA_MinigunWalkerAttack::HandleOverheatMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	if (!IsActive() || Phase != ETerMinigunAttackPhase::Overheat) return;
	FinishWithEvent(ResolveEndEvent(EndEvent));
}

void UTerGA_MinigunWalkerAttack::FinishWithEvent(FGameplayTag InEndEvent)
{
	if (!IsActive()) return;
	EndEvent = InEndEvent;
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

// 예열·들기·정면 맞추기·사격 중의 약한 경직만 사격을 유지한다. 끝 정렬·내리는 중·과열 중에는 GA 를 끝낸다.
bool UTerGA_MinigunWalkerAttack::CanPauseForHitReaction() const
{
	return IsActive() && (Phase == ETerMinigunAttackPhase::SpinUp || Phase == ETerMinigunAttackPhase::Raise
		|| Phase == ETerMinigunAttackPhase::Facing || Phase == ETerMinigunAttackPhase::Firing);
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
