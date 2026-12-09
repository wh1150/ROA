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
	constexpr float FanCheckInterval = 0.1f;         // 원거리 사격 부채꼴 이탈 확인 간격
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
	bFireWarningStarted = false;
	bSpinMode = false;
	bFarMode = false;
	bSweepMode = false;
	bReselectPending = false;
	FanOutsideStartTime = -1.0;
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
	// 패턴은 시작할 때 플레이어 거리로 고른다(원거리 전조 중 부채꼴을 벗어나면 다시 고른다).
	// 거리 조건에 맞는 패턴이 없으면 쏘지 않고 끝낸다(FireRestTime 뒤 다시 시도).
	if (!SelectPattern(*Enemy))
	{
		FinishWithEvent(FGameplayTag());
		return;
	}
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
		Enemy->HideFireWarning();

		// 취소될 때 사격용 Turn 몽타주가 아직 재생 중이면(다른 몽타주로 끊기지 않았으면) 함께 멈춘다.
		// 사격 시간이 끝나 멈출 때는 Turn 을 끝까지 돈다(총은 든 채 캐릭터의 추적이 이어받는다).
		UAnimInstance* AnimInstance = Enemy->GetMesh() ? Enemy->GetMesh()->GetAnimInstance() : nullptr;
		if (AnimInstance && bWasCancelled && bStepTurning && !Enemy->bTurnMontageEnded)
		{
			AnimInstance->Montage_Stop(TerMinigunAttackPrivate::TurnBlendOutTime, AnimInstance->GetCurrentActiveMontage());
		}
		bStepTurning = false;
		// 회전 사격이 취소되면 하체 회전도 그 자리에서 멈춘다(회전을 다 돌고 끝나면 몽타주 끝의 발 정리는 그대로 둔다).
		if (bWasCancelled) Enemy->StopSpinFireTurn();
		bSpinMode = false;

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
	TimerManager.ClearTimer(FanCheckTimerHandle);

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

	if (Phase == ETerMinigunAttackPhase::SpinUp && bReselectPending)
	{
		// 원거리 전조 중 부채꼴을 벗어나 쉬는 중: 조준만 플레이어를 따라가다 시간이 되면 거리로 패턴을 다시 고른다(원거리 사격 제외).
		Enemy->TrackAimToPlayer();
		if (Now < ReselectTime)
		{
			ScheduleTick();
			return;
		}
		bReselectPending = false;
		FacingTurnCount = 0;
		if (!SelectPattern(*Enemy, true))
		{
			FinishWithEvent(FGameplayTag());
			return;
		}
	}

	if (Phase == ETerMinigunAttackPhase::SpinUp && bSpinMode)
	{
		// 회전 사격: 몸을 돌리지 않고 바로 원형 전조. 그동안 상체(좌우)는 플레이어를 따라가 그 방향에서 회전을 시작하고,
		// 총은 나선 시작 반지름(SpinFireSpiralStartRadius) 바닥을 겨누도록 내린다.
		Enemy->TrackAimToPlayer();
		if (!bFireWarningStarted)
		{
			bFireWarningStarted = true;
			FireWarningEndTime = Now + Enemy->SpinFireWarningDuration;
			Enemy->ShowSpinFireWarning();
		}
		UpdateSpiralPitch(*Enemy, Enemy->SpinFireSpiralStartRadius * static_cast<float>(Enemy->GetActorScale3D().Z));
		Enemy->AimTargetRotation.Pitch = SpinAimPitch;
		if (Now >= FireWarningEndTime && Now >= SpinSoundEndTime) BeginSpinShooting(*Enemy);
		ScheduleTick();
		return;
	}

	if (Phase == ETerMinigunAttackPhase::Firing && bSpinMode)
	{
		// 상체 좌우 조준은 몸 기준으로 고정 → 몸(하체 회전 몽타주)이 도는 만큼 총구가 주위를 쓸고 지나간다. 탄은 총구 방향 그대로.
		// 높이는 탄이 바닥에 닿는 곳이 회전 진행도만큼 시작 반지름 → 원형 전조 반지름으로 넓어지게(나선) 맞춘다.
		// 시작 반지름은 워커 크기(액터 스케일)를 곱하고(총구 위치가 스케일만큼 멀다), 끝 반지름(최대 범위)은 월드 거리 그대로(원형 전조와 같음).
		const float SpiralStart = Enemy->SpinFireSpiralStartRadius * static_cast<float>(Enemy->GetActorScale3D().Z);
		const float SpiralRadius = FMath::Lerp(SpiralStart, FMath::Max(Enemy->SpinFireWarningRadius, SpiralStart), Enemy->GetSpinFireProgress());
		UpdateSpiralPitch(*Enemy, SpiralRadius);
		const FRotator Aim(SpinAimPitch, Enemy->GetActorRotation().Yaw + SpinAimRelativeYaw, 0.f);
		Enemy->AimTargetRotation = Aim;
		Enemy->AimTargetWorldLocation = Enemy->GetActorLocation() + Aim.Vector() * Enemy->MinAimDistance;

		ShotAccumulator += DeltaTime * Enemy->ShotsPerSecond;
		while (ShotAccumulator >= 1.f)
		{
			ShotAccumulator -= 1.f;
			FireSpinShot(*Enemy);
		}

		// 회전이 끝나면(몽타주가 끊겨도) 멈추고 자리를 옮긴다. 회전 몽타주 길이보다 훨씬 길면 안전하게 끝낸다.
		constexpr double MaxSpinFireTime = 8.0;
		if (Enemy->GetSpinFireProgress() >= 1.f || Now - FiringStartTime >= MaxSpinFireTime)
		{
			FinishWithEvent(TerEnemyNativeGameplayTags::Enemy_MinigunHeatVent);
			return;
		}
		ScheduleTick();
		return;
	}

	if (Phase == ETerMinigunAttackPhase::SpinUp)
	{
		// 예열 중 조준 AO 는 플레이어를 따라간다. 플레이어가 정면 밖이면 하체 Turn 으로 몸을 먼저 돌리고(한 번),
		// 캐릭터의 추적 Turn 이 돌고 있으면 끝나길 기다린다. 돈 뒤 전조를 시작한다(원거리면 부채꼴을 지금 플레이어 쪽으로 고정해 깔고
		// 이탈 확인을 시작). 전조 동안은 Turn 없이 선이 자라며(근거리 = 총구 방향, 원거리 = 플레이어 쪽), 전조가 끝나는 순간(예열도 끝났으면) 쏜다.
		// 휩쓸기는 전조가 시작되면 플레이어를 따라가지 않고 시작 방향을 겨눈다(아래 AimAreaYaw).
		const bool bArea = bSweepMode;
		if (!bArea || !bFireWarningStarted) Enemy->TrackAimToPlayer();
		const float WarningDuration = GetWarningDuration(*Enemy);
		if (!bFireWarningStarted)
		{
			if (Enemy->IsTrackTurning() || UpdateFacingTurn(*Enemy))
			{
				ScheduleTick();
				return;
			}
			bFireWarningStarted = true;
			FireWarningEndTime = Now + WarningDuration;
			if (bFarMode)
			{
				FanApex = Enemy->GetActorLocation();
				FanYaw = (TargetPlayer->GetActorLocation() - FanApex).GetSafeNormal2D().Rotation().Yaw;
				Enemy->ShowFireWarningFan(FanApex, FanYaw, Enemy->FireWarningFanRadius, Enemy->FireWarningFanAngle);
				FTimerManagerTimerParameters TimerParameters;
				TimerParameters.bLoop = true;
				TimerParameters.bMaxOncePerFrame = true;
				GetWorld()->GetTimerManager().SetTimer(FanCheckTimerHandle, this, &ThisClass::CheckPlayerInFan, TerMinigunAttackPrivate::FanCheckInterval, TimerParameters);
			}
			else if (bArea)
			{
				// 휩쓸기: 부채꼴만(추적 선 없음), 지금 플레이어 쪽으로 고정. 첫 휩쓸기 방향은 무작위.
				FanApex = Enemy->GetActorLocation();
				FanYaw = (TargetPlayer->GetActorLocation() - FanApex).GetSafeNormal2D().Rotation().Yaw;
				SweepDirection = FMath::RandBool() ? 1.f : -1.f;
				Enemy->ShowFireWarningFan(FanApex, FanYaw, Enemy->SweepFanRadius, Enemy->SweepFanAngle);
			}
		}

		if (bArea)
		{
			if (bFireWarningStarted) AimAreaYaw(*Enemy, GetAreaYaw(*Enemy, 0.0));
		}
		else if (WarningDuration > 0.f)
		{
			// 근거리는 총구 방향, 원거리는 플레이어 쪽으로 자란다(처음 빠르게, 나중에 느리게). 예열을 기다리는 동안은 다 자란 채.
			const float Progress = 1.f - static_cast<float>(FMath::Max(FireWarningEndTime - Now, 0.0) / WarningDuration);
			UpdateWarningLine(*Enemy, TargetPlayer->GetActorLocation(), Progress);
		}

		if (Now >= FireWarningEndTime && Now >= SpinSoundEndTime)
		{
			// 근거리는 첫 탄에 선을 끈다. 원거리는 사격 중에도 부채꼴·선을, 휩쓸기는 부채꼴을 남긴다.
			if (!bFarMode && !bArea) Enemy->HideFireWarning();
			BeginShooting(*Enemy);
		}
		ScheduleTick();
		return;
	}

	// ---- 휩쓸기 사격(추적 없음, 몸은 돌지 않음)
	if (bSweepMode)
	{
		const double Elapsed = Now - FiringStartTime;
		const float Yaw = GetAreaYaw(*Enemy, Elapsed);
		AimAreaYaw(*Enemy, Yaw);
		// 부채꼴 위 레이더 선을 총구 방향에 둔다. 방향 = 지금 몇 번째 휩쓸기인지(짝수 = 첫 방향, 홀수 = 되돌아옴).
		const int32 Count = FMath::Max(Enemy->SweepCount, 1);
		const float Progress = FMath::Clamp(static_cast<float>(Elapsed / FMath::Max(Enemy->SweepDuration, 0.1f)), 0.f, 1.f);
		const int32 Leg = FMath::Min(FMath::FloorToInt(Progress * Count), Count - 1);
		Enemy->SetFireWarningFanSweep(FMath::FindDeltaAngleDegrees(FanYaw, Yaw), Leg % 2 == 0 ? SweepDirection : -SweepDirection);
		ShotAccumulator += DeltaTime * Enemy->ShotsPerSecond;
		while (ShotAccumulator >= 1.f)
		{
			ShotAccumulator -= 1.f;
			FireAreaShot(*Enemy, Yaw);
		}
		if (Elapsed >= Enemy->SweepDuration)
		{
			FinishWithEvent(TerEnemyNativeGameplayTags::Enemy_MinigunHeatVent);
			return;
		}
		ScheduleTick();
		return;
	}

	// ---- 사격
	UpdateAimPoint(*Enemy, DeltaTime);
	if (bFarMode) ClampAimPointToFan(*Enemy);
	ApplyAim(*Enemy, DeltaTime);
	UpdateFiringTurn(*Enemy);
	if (bFarMode)
	{
		// 다 자란 선이 조준 방향(총알이 향하는 논리 조준점)을 따라간다.
		UpdateWarningLine(*Enemy, AimPoint, 1.f);
	}

	ShotAccumulator += DeltaTime * Enemy->ShotsPerSecond;
	while (ShotAccumulator >= 1.f)
	{
		ShotAccumulator -= 1.f;
		FireOnce(*Enemy);
	}

	// 사격 시간이 끝나면 멈추고 자리를 옮긴다(StateTree).
	if (Now - FiringStartTime >= (bFarMode ? Enemy->FarFireDuration : Enemy->FireDuration))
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
	// 사격 중 따라가기(조준 AO ±MaxAimYaw + FiringTurnStartYaw 를 넘으면 하체 Turn)가 이어서 쫓는다.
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
	FanOutsideStartTime = -1.0;

	FVector MuzzleStart;
	FVector MuzzleDirection;
	WalkInStart = Enemy.GetMuzzleRay(MuzzleStart, MuzzleDirection)
		? MuzzleStart + MuzzleDirection * FVector::Dist(MuzzleStart, PlayerAimLocation)
		: PlayerAimLocation;
	AimPoint = WalkInStart;

	Enemy.SetFiring(true);
	ShotAccumulator = 1.f; // 첫 탄은 바로
}

void UTerGA_MinigunWalkerAttack::BeginSpinShooting(ATerMinigunWalkerCharacter& Enemy)
{
	SpinAimRelativeYaw = Enemy.ContinuousAimYaw;
	if (!Enemy.StartSpinFireTurn())
	{
		bSpinMode = false;
		Enemy.HideFireWarning();
		BeginShooting(Enemy);
		return;
	}

	Phase = ETerMinigunAttackPhase::Firing;
	const double Now = GetWorld()->GetTimeSeconds();
	FiringStartTime = Now;
	AimPoseReadyTime = Now;
	bHasSpinPrevHitCenter = false;
	Enemy.SetFiring(true);
	ShotAccumulator = 1.f; // 첫 탄은 바로
}

// 지금 총구 선이 바닥에 닿는 거리(몸 중심부터)를 재서, 지금 보이는 AO 높이에서 차이만큼 고친 높이를 목표로 한다
// (쌓지 않으므로 AO 가 각속도 제한으로 늦게 따라와도 넘치지 않는다). 거리 1cm 당 SpiralPitchPerCm 도.
void UTerGA_MinigunWalkerAttack::UpdateSpiralPitch(const ATerMinigunWalkerCharacter& Enemy, float TargetRadius)
{
	constexpr float SpiralPitchPerCm = 0.12f;      // 총구 지면 거리는 AO 아래쪽에서 1도에 약 6cm 바뀐다
	constexpr float SpiralPitchMaxStep = 10.f;      // 한 번에 바꾸는 최대 각도(바닥을 못 보면 이만큼 내린다)
	const float Current = static_cast<float>(Enemy.AimWorldRotation.Pitch);
	float Distance = 0.f;
	const float Delta = Enemy.GetMuzzleGroundDistance(Distance)
		? FMath::Clamp((Distance - TargetRadius) * SpiralPitchPerCm, -SpiralPitchMaxStep, SpiralPitchMaxStep)
		: SpiralPitchMaxStep;
	SpinAimPitch = FMath::Clamp(Current - Delta, -Enemy.MaxAimPitchDown, Enemy.MaxAimPitch);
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
	const float MaxYaw = (bFarMode ? Enemy.FarTrackYawSpeed : Enemy.TrackYawSpeed) * DeltaTime;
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
		if (ATerCharacter* HitPlayer = Cast<ATerCharacter>(Hit.GetActor())) ApplyShotHit(Enemy, *HitPlayer, Hit, ShotDirection);
	}

	PlayShotTrail(Enemy, MuzzleStart, TraceEnd, ShotDirection, bHit, Hit);
	// 사격 소리는 탄마다 내지 않고 사격하는 동안 루프로 낸다(캐릭터 SetFiring).
}

// 탄 하나가 플레이어에게 맞으면 피해를 적용하고, 강인도 파괴 시 중간 경직을 요청한다.
void UTerGA_MinigunWalkerAttack::ApplyShotHit(ATerMinigunWalkerCharacter& Enemy, ATerCharacter& HitPlayerRef, const FHitResult& Hit, const FVector& ShotDirection, float DamageScale)
{
	ATerCharacter* HitPlayer = &HitPlayerRef;
	static const FName MinigunShotHitId(TEXT("MinigunShot"));
	FTerCombatHitDispatchParams Params;
	Params.SourceAbilitySystem = GetAbilitySystemComponentFromActorInfo();
	Params.SourceObject = this;
	Params.Target = HitPlayer;
	Params.HitResult = Hit;
	Params.HitId = MinigunShotHitId;
	Params.AttackDirection = ShotDirection;
	Params.FixedDamage = Damage * DamageScale;
	Params.PoiseDamage = PoiseDamage;
	Params.bCanBeGuarded = true;
	Params.ReactionStage = TerCombatGameplayTags::Reaction_Medium;

	// 경직과 별도로 맞은 플레이어를 탄이 날아온 수평 방향으로 살짝 민다.
	// 가드 중에도 민다. 퍼펙트 가드·회피 무적이면 밀지 않는다(맞기 전 상태로 판단). 사망하면 밀지 않는다.
	const UAbilitySystemComponent* PlayerAbilitySystem = HitPlayer->GetAbilitySystemComponent();
	const bool bProtected = PlayerAbilitySystem && (PlayerAbilitySystem->HasMatchingGameplayTag(TerCombatGameplayTags::State_PerfectGuard)
		|| PlayerAbilitySystem->HasMatchingGameplayTag(TerCombatGameplayTags::State_DodgeInvulnerable));
	Params.ReflectableShot = Enemy.MakeReflectableShot(Params.PoiseDamage, Params.HitResult);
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

// 맞은 곳이 총구보다 뒤(총열과 겹친 플레이어)면 탄 궤적이 뒤로 그려지지 않게 총구 앞 짧은 궤적만 그린다.
void UTerGA_MinigunWalkerAttack::PlayShotTrail(ATerMinigunWalkerCharacter& Enemy, const FVector& MuzzleStart, const FVector& TraceEnd, const FVector& ShotDirection, bool bHit, const FHitResult& Hit) const
{
	const bool bHitBehindMuzzle = bHit && FVector::DotProduct(Hit.ImpactPoint - MuzzleStart, ShotDirection) <= 0.f;
	if (bHitBehindMuzzle)
	{
		Enemy.PlayShotVFX(MuzzleStart, MuzzleStart + ShotDirection * 100.f, ShotDirection, FHitResult{});
	}
	else
	{
		Enemy.PlayShotVFX(MuzzleStart, TraceEnd, ShotDirection, bHit ? Hit : FHitResult{});
		Enemy.BreakBreakablesAlongShot(MuzzleStart, bHit ? Hit.ImpactPoint : TraceEnd);
	}
}

// 회전 사격 탄 하나. 탄착 중심 = 지금 총구 선이 바닥에 닿는 곳(나선을 따라 움직임).
// 보이는 탄은 산탄처럼 탄착 중심 둘레 SpinFireHitRadius 원 안 무작위 지점으로 날아가 바닥에 박힌다(연출, 피해 없음).
// 피해는 이 원으로 판정한다: 지난 탄의 탄착 중심 → 이번 탄착 중심을 원이 쓸고 지나간 띠 안에 플레이어가 있으면 맞음
// (빠르게 돌아도 원이 플레이어를 건너뛰지 않는다). 총구와 플레이어 사이가 벽에 막히면 맞지 않는다.
void UTerGA_MinigunWalkerAttack::FireSpinShot(ATerMinigunWalkerCharacter& Enemy)
{
	FVector MuzzleStart;
	FVector MuzzleForward;
	if (!Enemy.GetMuzzleRay(MuzzleStart, MuzzleForward)) return;

	const double FootZ = Enemy.GetActorLocation().Z - Enemy.GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector Forward2D = MuzzleForward.GetSafeNormal2D();
	const FVector Center = MuzzleForward.Z < -0.02
		? MuzzleStart + MuzzleForward * ((FootZ - MuzzleStart.Z) / MuzzleForward.Z)
		: FVector(MuzzleStart.X, MuzzleStart.Y, FootZ) + Forward2D * Enemy.SpinFireWarningRadius;
	const float HitRadius = FMath::Max(Enemy.SpinFireHitRadius, 1.f);

	// 연출 탄: 원 안 무작위 지점으로
	const FVector2D Offset = FMath::RandPointInCircle(HitRadius);
	const FVector ShotDirection = (Center + FVector(Offset.X, Offset.Y, 0.f) - MuzzleStart).GetSafeNormal();
	const FVector TraceEnd = MuzzleStart + ShotDirection * Enemy.FireTraceLength;
	const FVector TraceStart = MuzzleStart - ShotDirection * Enemy.GetBarrelLength();
	FHitResult VisualHit;
	const bool bVisualHit = Enemy.TraceCombatLine(TraceStart, TraceEnd, VisualHit);
	PlayShotTrail(Enemy, MuzzleStart, TraceEnd, ShotDirection, bVisualHit, VisualHit);

	// 피해 판정: 탄착 원이 지난 탄 이후 쓸고 지나간 띠
	const FVector PrevCenter = bHasSpinPrevHitCenter ? SpinPrevHitCenter : Center;
	SpinPrevHitCenter = Center;
	bHasSpinPrevHitCenter = true;
	ATerCharacter* Player = TargetPlayer.Get();
	if (!IsValid(Player)) return;
	const FVector PlayerFoot(Player->GetActorLocation().X, Player->GetActorLocation().Y, Center.Z);
	const FVector From(PrevCenter.X, PrevCenter.Y, Center.Z);
	if (FMath::PointDistToSegment(PlayerFoot, From, Center) > HitRadius) return;
	if (Enemy.IsAimBlockedByWorld(MuzzleStart, PlayerAimLocation, *Player)) return;

	const FVector ToPlayer = (PlayerAimLocation - MuzzleStart).GetSafeNormal();
	UPrimitiveComponent* PlayerCapsule = Player->GetCapsuleComponent();
	const FHitResult PlayerHit(Player, PlayerCapsule, PlayerAimLocation, -ToPlayer);
	ApplyShotHit(Enemy, *Player, PlayerHit, ToPlayer);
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

bool UTerGA_MinigunWalkerAttack::SwitchToSpinFire()
{
	ATerMinigunWalkerCharacter* Enemy = ActiveEnemy.Get();
	if (!IsActive() || bSpinMode || !IsValid(Enemy)) return false;

	// 지금 사격(전조 선·부채꼴, 부채꼴 확인, 사격용 Turn, 연사)을 멈춘다. 총열은 계속 돈다.
	GetWorld()->GetTimerManager().ClearTimer(FanCheckTimerHandle);
	Enemy->HideFireWarning();
	if (bStepTurning && !Enemy->bTurnMontageEnded)
	{
		if (UAnimInstance* AnimInstance = Enemy->GetMesh() ? Enemy->GetMesh()->GetAnimInstance() : nullptr)
		{
			AnimInstance->Montage_Stop(TerMinigunAttackPrivate::TurnBlendOutTime, AnimInstance->GetCurrentActiveMontage());
		}
	}
	bStepTurning = false;
	Enemy->SetFiring(false);

	// 회전 사격 전조부터. 약한 경직으로 멈춰 있으면 재개(ResumeAfterHitReaction) 뒤 이어서 한다.
	bFarMode = false;
	bSweepMode = false;
	bReselectPending = false;
	bSpinMode = true;
	Phase = ETerMinigunAttackPhase::SpinUp;
	bFireWarningStarted = false;
	return true;
}

void UTerGA_MinigunWalkerAttack::PauseForHitReaction()
{
	if (!IsActive() || bPausedByHitReaction) return;
	bPausedByHitReaction = true;

	// 전조 중 경직되면 전조(선·부채꼴)를 끄고, 재개 뒤 처음부터 다시 보인다(전조 시간을 다 본 뒤에만 쏜다).
	if (Phase == ETerMinigunAttackPhase::SpinUp && bFireWarningStarted)
	{
		bFireWarningStarted = false;
		GetWorld()->GetTimerManager().ClearTimer(FanCheckTimerHandle);
		if (ATerMinigunWalkerCharacter* Enemy = ActiveEnemy.Get()) Enemy->HideFireWarning();
	}
}

// 원거리 사격: 플레이어가 부채꼴(전조 시작 때 고정)을 벗어나면 사격 시간 끝과 같이 멈춘다. 경직으로 멈춘 동안은 보지 않는다.
void UTerGA_MinigunWalkerAttack::CheckPlayerInFan()
{
	if (!IsActive() || bPausedByHitReaction || !bFarMode) return;
	ATerMinigunWalkerCharacter* Enemy = ActiveEnemy.Get();
	if (!IsValid(Enemy) || !TargetPlayer.IsValid()) return;   // 대상 상실은 TickAttack 이 처리
	const bool bInside = Enemy->IsInFireWarningFan(FanApex, FanYaw, TargetPlayer->GetActorLocation());

	// 전조 중 벗어남: 전조를 끄고 잠시 뒤 거리로 패턴을 다시 고른다.
	if (Phase == ETerMinigunAttackPhase::SpinUp)
	{
		if (!bInside) StartPatternRetry(*Enemy);
		return;
	}

	// 사격 중 벗어남: FarFireLeaveGraceTime 동안 더 쏜 뒤 멈춘다(그 안에 돌아오면 계속 쏜다).
	if (bInside)
	{
		FanOutsideStartTime = -1.0;
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (FanOutsideStartTime < 0.0) FanOutsideStartTime = Now;
	if (Now - FanOutsideStartTime >= Enemy->FarFireLeaveGraceTime)
	{
		FinishWithEvent(TerEnemyNativeGameplayTags::Enemy_MinigunHeatVent);
	}
}

// 원거리 사격: 조준점이 부채꼴 각도 밖으로 나가지 않게 부채꼴 꼭짓점 둘레로 가장 가까운 끝 각도까지 돌려 놓는다
// (플레이어가 부채꼴 밖으로 나가도 끝 각도를 유지한 채 FarFireLeaveGraceTime 동안 쏜다).
void UTerGA_MinigunWalkerAttack::ClampAimPointToFan(const ATerMinigunWalkerCharacter& Enemy)
{
	const FVector Offset = AimPoint - FanApex;
	if (Offset.SizeSquared2D() < 1.f) return;
	const float HalfAngle = FMath::Clamp(Enemy.FireWarningFanAngle * 0.5f, 0.f, 90.f);
	const float Relative = FMath::FindDeltaAngleDegrees(FanYaw, static_cast<float>(Offset.Rotation().Yaw));
	const float Clamped = FMath::Clamp(Relative, -HalfAngle, HalfAngle);
	if (FMath::IsNearlyEqual(Relative, Clamped)) return;
	AimPoint = FanApex + Offset.RotateAngleAxis(Clamped - Relative, FVector::UpVector);
}

void UTerGA_MinigunWalkerAttack::StartPatternRetry(ATerMinigunWalkerCharacter& Enemy)
{
	GetWorld()->GetTimerManager().ClearTimer(FanCheckTimerHandle);
	Enemy.HideFireWarning();
	bFireWarningStarted = false;
	bReselectPending = true;
	ReselectTime = GetWorld()->GetTimeSeconds() + Enemy.FarFireRetryDelay;
	FanOutsideStartTime = -1.0;
}

// 등 뒤 연속 피격 회전 사격 요청이 아니면, 플레이어 수평 거리가 MinDistance 이상인 패턴(회전 사격은 MaxDistance 이하) 중 Weight 비율로 무작위.
// bExcludeFar 면 원거리 사격은 후보에서 뺀다(부채꼴 이탈 뒤 다시 고르기). 후보가 없으면 false(쏘지 않는다).
bool UTerGA_MinigunWalkerAttack::SelectPattern(ATerMinigunWalkerCharacter& Enemy, bool bExcludeFar)
{
	const float Distance = static_cast<float>(FVector::Dist2D(Enemy.GetActorLocation(), TargetPlayer->GetActorLocation()));
	bFarMode = false;
	bSweepMode = false;
	bSpinMode = Enemy.ShouldStartSpinFire(Distance);
	if (bSpinMode) return true;

	enum class EKind : uint8 { Near, Far, Sweep, Spin };
	struct FCandidate { EKind Kind; float Weight; };
	TArray<FCandidate, TInlineAllocator<4>> Candidates;
	float TotalWeight = 0.f;
	auto AddCandidate = [&](bool bInRange, float Weight, EKind Kind)
	{
		if (!bInRange || Weight <= 0.f) return;
		Candidates.Add({ Kind, Weight });
		TotalWeight += Weight;
	};
	auto AddMinCandidate = [&](const FTerMinigunFirePatternSelect& Select, EKind Kind)
	{
		AddCandidate(Distance >= Select.MinDistance, Select.Weight, Kind);
	};
	AddMinCandidate(Enemy.NearFirePattern, EKind::Near);
	if (!bExcludeFar) AddMinCandidate(Enemy.FarFirePattern, EKind::Far);
	AddMinCandidate(Enemy.SweepFirePattern, EKind::Sweep);
	AddCandidate(IsValid(Enemy.SpinFireMontage) && Distance <= Enemy.SpinFirePattern.MaxDistance, Enemy.SpinFirePattern.Weight, EKind::Spin);
	if (TotalWeight <= 0.f) return false;

	float Pick = FMath::FRand() * TotalWeight;
	EKind Chosen = Candidates.Last().Kind;
	for (const FCandidate& Candidate : Candidates)
	{
		if (Pick < Candidate.Weight)
		{
			Chosen = Candidate.Kind;
			break;
		}
		Pick -= Candidate.Weight;
	}
	bSpinMode = Chosen == EKind::Spin;
	bFarMode = Chosen == EKind::Far;
	bSweepMode = Chosen == EKind::Sweep;
	return true;
}

// 휩쓸기: SweepDuration 동안 부채꼴 끝↔끝을 SweepCount 번 일정한 속도로 왕복(한 번 = SweepDuration / SweepCount).
// 예) 3초·3번·왼쪽 시작 = 좌→우, 우→좌, 좌→우 각 1초.
float UTerGA_MinigunWalkerAttack::GetAreaYaw(const ATerMinigunWalkerCharacter& Enemy, double Elapsed) const
{
	const float HalfAngle = Enemy.SweepFanAngle * 0.5f;
	const float Count = static_cast<float>(FMath::Max(Enemy.SweepCount, 1));
	// S = 지금까지 휩쓴 횟수(0~Count). 짝수 구간은 시작 끝 → 반대 끝, 홀수 구간은 되돌아온다(삼각파).
	const float S = FMath::Clamp(static_cast<float>(Elapsed / FMath::Max(Enemy.SweepDuration, 0.1f)), 0.f, 1.f) * Count;
	const float T = 1.f - FMath::Abs(FMath::Fmod(S, 2.f) - 1.f);
	return FanYaw + SweepDirection * (-HalfAngle + 2.f * HalfAngle * T);
}

// 부채꼴 꼭짓점에서 Yaw 방향 반지름 지점, 높이는 플레이어 상체(조준 위치) — 정면으로 쏘아 상체에 맞을 수 있게.
FVector UTerGA_MinigunWalkerAttack::GetAreaPoint(const ATerMinigunWalkerCharacter& Enemy, float Yaw) const
{
	FVector Point = FanApex + FRotator(0.f, Yaw, 0.f).Vector() * Enemy.SweepFanRadius;
	Point.Z = PlayerAimLocation.Z;
	return Point;
}

void UTerGA_MinigunWalkerAttack::AimAreaYaw(ATerMinigunWalkerCharacter& Enemy, float Yaw) const
{
	const FVector Point = GetAreaPoint(Enemy, Yaw);
	Enemy.AimTargetWorldLocation = Point;
	Enemy.AimTargetRotation = Enemy.GetAimPoseRotation(Point, Yaw);
}

// 휩쓸기 탄 하나: 총구에서 부채꼴 반지름 지점(플레이어 상체 높이)까지. 실제 궤적이 플레이어에 닿으면 피격.
void UTerGA_MinigunWalkerAttack::FireAreaShot(ATerMinigunWalkerCharacter& Enemy, float ShotYaw)
{
	FVector MuzzleStart;
	FVector MuzzleForward;
	if (!Enemy.GetMuzzleRay(MuzzleStart, MuzzleForward)) return;

	const FVector ToTarget = GetAreaPoint(Enemy, ShotYaw) - MuzzleStart;
	const float Length = static_cast<float>(ToTarget.Size());
	if (Length < 1.f) return;
	const FVector ShotDirection = FMath::VRandCone(ToTarget / Length, FMath::DegreesToRadians(Enemy.ShotSpreadAngle));
	const FVector TraceEnd = MuzzleStart + ShotDirection * Length;
	const FVector TraceStart = MuzzleStart - ShotDirection * Enemy.GetBarrelLength();

	FHitResult Hit;
	const bool bHit = Enemy.TraceCombatLine(TraceStart, TraceEnd, Hit);
	if (bHit)
	{
		if (ATerCharacter* HitPlayer = Cast<ATerCharacter>(Hit.GetActor())) ApplyShotHit(Enemy, *HitPlayer, Hit, ShotDirection, Enemy.SweepDamageScale);
	}
	PlayShotTrail(Enemy, MuzzleStart, TraceEnd, ShotDirection, bHit, Hit);
}

// 근거리: 총구 방향으로 안쪽 원호(FireWarningStartOffset)부터 진행도만큼 NearFireWarningLength 까지 자란다(총구를 따라 돈다).
// 원거리: 부채꼴 꼭짓점에서 FarTarget 쪽으로, 부채꼴 안쪽 원호부터 진행도만큼 부채꼴 끝(반지름)까지 자란다(안쪽 원호가 부채꼴과 같은 원).
void UTerGA_MinigunWalkerAttack::UpdateWarningLine(ATerMinigunWalkerCharacter& Enemy, const FVector& FarTarget, float Progress) const
{
	if (!bFarMode)
	{
		FVector Apex;
		float Yaw = 0.f;
		Enemy.GetNearFireWarningRay(Apex, Yaw);
		Enemy.ShowFireWarningLine(*TargetPlayer, Apex, Yaw, Enemy.FireWarningStartOffset,
			Enemy.FireWarningStartOffset + Enemy.NearFireWarningLength * Enemy.GetFireWarningGrowth(Progress), Enemy.NearFireWarningWidth);
		return;
	}

	const FVector ToTarget = (FarTarget - FanApex).GetSafeNormal2D();
	const float TargetYaw = ToTarget.IsNearlyZero() ? FanYaw : static_cast<float>(ToTarget.Rotation().Yaw);
	const float Inner = FMath::Min(Enemy.FireWarningFanInnerRadius, Enemy.FireWarningFanRadius - 1.f);
	// 선 폭이 부채꼴 밖으로 나가지 않게: 방향은 부채꼴 끝 각도까지 따라가고, 끝에 가까워지면 띠를 부채꼴 안쪽으로 옆으로 민다.
	// 띠 바깥 가장자리가 안쪽 원호와 만나는 모서리가 가장 먼저 부채꼴 끝선에 닿으므로(끝선까지 남은 각도 Gap),
	// 바깥 가장자리의 옆 거리가 Inner * sin(Gap) 을 넘지 않게 민다. 끝 각도(Gap 0)에서는 폭 절반만큼 밀려 긴 변이 끝선과 겹친다.
	const float HalfAngle = FMath::Clamp(Enemy.FireWarningFanAngle * 0.5f, 0.f, 90.f);
	const float Relative = FMath::Clamp(FMath::FindDeltaAngleDegrees(FanYaw, TargetYaw), -HalfAngle, HalfAngle);
	const float Gap = HalfAngle - FMath::Abs(Relative);
	const float HalfWidth = Enemy.FireWarningWidth * 0.5f;
	const float Shift = FMath::Clamp(HalfWidth - Inner * FMath::Sin(FMath::DegreesToRadians(Gap)), 0.f, HalfWidth);
	// Relative + = 오른쪽 끝에 가까움 → 왼쪽(-)으로 민다.
	const float Lateral = Relative > 0.f ? -Shift : Shift;
	const float Outer = Inner + (Enemy.FireWarningFanRadius - Inner) * Enemy.GetFireWarningGrowth(Progress);
	Enemy.ShowFireWarningLine(*TargetPlayer, FanApex, FanYaw + Relative, Inner, Outer, Enemy.FireWarningWidth, Lateral);
}

float UTerGA_MinigunWalkerAttack::GetWarningDuration(const ATerMinigunWalkerCharacter& Enemy) const
{
	if (bSweepMode) return Enemy.SweepWarningDuration;
	return bFarMode ? Enemy.FarFireWarningDuration : Enemy.FireWarningDuration;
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
