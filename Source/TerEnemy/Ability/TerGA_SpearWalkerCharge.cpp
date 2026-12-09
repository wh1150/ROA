#include "TerGA_SpearWalkerCharge.h"
#include "Character/TerMeleeWalkerCharacter.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "AI/Combat/TerAIAttackTraceComponent.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Navigation/PathFollowingComponent.h"
#include "Controller/TerMeleeWalkerAIController.h"
#include "Common/TerEnemyNativeGameplayTags.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Combat/TerEnemyCombatComponent.h"
#include "Character/TerCharacter.h"
#include "Combat/Component/TerDamageReceiverComponent.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Combat/Damage/TerDamageTypes.h"
#include "Combat/Component/TerPlayerCombatComponent.h"
#include "MotionWarpingComponent.h"
#include "Common/TerWeaponAirTrailComponent.h"
#include "AbilitySystemComponent.h"
#include "Player/TerPlayerTags.h"

UTerGA_SpearWalkerCharge::UTerGA_SpearWalkerCharge()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
	
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Reacting);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Dead);
}

void UTerGA_SpearWalkerCharge::SetAttackDamage(float InDamage, float InPoiseDamage)
{
	Damage = InDamage;
	PoiseDamage = InPoiseDamage;
}

void UTerGA_SpearWalkerCharge::StartChargeLoop()
{
	if (!IsActive()) return;

	ATerMeleeWalkerCharacter* Enemy = ActiveEnemy.Get();
	if (!IsValid(Enemy) || !IsValid(Enemy->GetMeleeAIController())) return;
	
	ATerMeleeWalkerAIController* AI = Enemy->GetMeleeAIController();
	
	const EPathFollowingRequestResult::Type Result = AI->StartChargeMovement(ChargeAcceptanceRadius);
	if (Result == EPathFollowingRequestResult::RequestSuccessful)
	{
		bInitialChargeAlignmentCompleted = false;
		PrevYawInLoop = Enemy->GetActorRotation().Yaw;
		AccumulatedYawInLoop = 0.f;
		GetWorld()->GetTimerManager().SetTimer(CheckRotationTimerHandle, this, &ThisClass::CheckRotationInLoop, 1.f, true);
	}
	if (Result == EPathFollowingRequestResult::AlreadyAtGoal)
	{
		BeginChargeFinisher();
	}
	if (Result == EPathFollowingRequestResult::Failed)
	{
		OnMontageCancelled();
	}
}

// Return home 시 GA 취소 용도.
void UTerGA_SpearWalkerCharge::AbortChargeGA()
{
	if (!IsActive()) return;
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}


void UTerGA_SpearWalkerCharge::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	
	ATerMeleeWalkerCharacter* Enemy = Cast<ATerMeleeWalkerCharacter>(GetAvatarActorFromActorInfo());
	UAnimInstance* AnimInstance = Enemy->GetMesh()->GetAnimInstance();
	if (!IsValid(Enemy) || !IsValid(AnimInstance) || !IsValid(Enemy->TargetPlayer)|| !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		OnMontageCancelled();
		return;
	}
	
	ChargeAnimInstance = AnimInstance;
	PreviousChargeRootMotionMode = AnimInstance->RootMotionMode;
	AnimInstance->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
	
	ActiveEnemy = Enemy;
	Enemy->GetCharacterMovement()->MaxWalkSpeed = ChargeSpeed;
	Enemy->GetMeleeAIController()->OnChargeMoveFinished.BindUObject(this, &ThisClass::HandleChargeMoveFinished);
	Enemy->AttackTrace->OnTraceHit.AddUniqueDynamic(this, &ThisClass::HandleAttackTraceHit);
	Enemy->AttackTrace->BeginAttack();
	
	UAbilityTask_PlayMontageAndWait* Task = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this, NAME_None, Enemy->ReservedAttackMontage, 1.f, NAME_None, 
		true, 1.f, 0.f, true);
	
	Task->OnCompleted.AddDynamic(this, &ThisClass::OnMontageCompleted);
	Task->OnInterrupted.AddDynamic(this, &ThisClass::OnMontageCancelled);
	Task->OnCancelled.AddDynamic(this, &ThisClass::OnMontageCancelled);
	
	BoundDamageReceiver = Enemy->TargetPlayer->GetDamageReceiverComponent();
	CombatResolvedHandle = BoundDamageReceiver->OnCombatResolved.AddUObject(this, &ThisClass::HandlePlayerCombatResolved);

	// 몽타주 시작
	Task->ReadyForActivation();
}

void UTerGA_SpearWalkerCharge::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (!IsActive()) return;
	
	GetWorld()->GetTimerManager().ClearTimer(RepeatDamageTimerHandle);
	RepeatHitVFX = FTerHitVFXRequest();
	GetWorld()->GetTimerManager().ClearTimer(CheckRotationTimerHandle);
	
	if (UTerDamageReceiverComponent* Receiver = BoundDamageReceiver.Get())
	{
		Receiver->OnCombatResolved.Remove(CombatResolvedHandle);
	}
	
	if (IsValid(ActiveEnemy.Get()))
	{
		ActiveEnemy->GetCharacterMovement()->MaxWalkSpeed = ActiveEnemy->DefaultWalkSpeed;
		ActiveEnemy->AttackTrace->OnTraceHit.RemoveDynamic(this, &ThisClass::HandleAttackTraceHit);
		ActiveEnemy->AttackTrace->EndAttack();
		ActiveEnemy->WeaponAirTrail->StopTrail();
		// 스포너 리셋 등으로 컨트롤러가 먼저 제거됐을 수 있다.
		if (IsValid(ActiveEnemy->GetMeleeAIController()))
		{
			ActiveEnemy->GetMeleeAIController()->OnChargeMoveFinished.Unbind();
			ActiveEnemy->GetMeleeAIController()->StopChargeMovement();
		}
		ActiveEnemy->MotionWarpingComponent->RemoveWarpTarget(TEXT("ChargeFinishTarget"));
		ActiveEnemy->LastAttackEndTime = GetWorld()->GetTimeSeconds();
	}
	ActiveEnemy.Reset();
	
	if (const ATerCharacter* Player = RepeatTarget.Get())
	{
		if (UTerPlayerCombatComponent* Combat = Player->GetPlayerCombatComponent())
		{
			Combat->StopChargePush();
		}
	}
	
	if (UAnimInstance* AnimInstance = ChargeAnimInstance.Get())
	{
		AnimInstance->SetRootMotionMode(PreviousChargeRootMotionMode);
	}
	
	bChargeHitConfirmed = false;
	bRepeatDamageStarted = false;
	bChargeFinisherStarted = false;
	bRepeatStartedWithGuard = false;
	bInitialChargeAlignmentCompleted = false;
	
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UTerGA_SpearWalkerCharge::HandleAttackTraceHit(const FHitResult& Hit, FName HitId, bool bCanBeGuarded, FGameplayTag ReactionStageOverride)
{
	ATerMeleeWalkerCharacter* Enemy = ActiveEnemy.Get();
	if (!IsActive() || !IsValid(Enemy) || !IsValid(Hit.GetActor())) return;
	if (Hit.GetActor()->IsA<ATerWalkerCharacter>()) return;   // Walker끼리는 피격되지 않는다
	
	const bool bLoopHit = HitId == TEXT("ChargeLoop");
	if (bLoopHit && bRepeatDamageStarted) return;

	FTerCombatHitDispatchParams Params;
	Params.SourceAbilitySystem = GetAbilitySystemComponentFromActorInfo();
	Params.Target = Hit.GetActor();
	Params.HitResult = Hit;
	Params.HitId = HitId;
	Params.AttackDirection = Enemy ? Hit.GetActor()->GetActorLocation() - Enemy->GetActorLocation() : FVector::ZeroVector;
	Params.bCanBeGuarded = bCanBeGuarded;
	Params.ReactionStage = ReactionStageOverride;
	Params.FixedDamage = Damage / 5.f;
	Params.PoiseDamage = PoiseDamage / 5.f;
	Params.HitVFX = Enemy->AttackTrace ? Enemy->AttackTrace->GetHitVFX() : FTerHitVFXRequest();
	Params.AttackVFXActor = Enemy;
	
	// 마지막 찌르기 데미지 설정
	if (!bLoopHit)
	{
		Params.FixedDamage = Damage / 2.f;
		Params.PoiseDamage = PoiseDamage / 2.f;
	}

	FTerCombatHitDispatcher::Dispatch(Params);
	
	// 마지막 찌르기는 피해만 처리하고 반복 타격을 시작하지 않는다.
	if (!IsActive() || !bLoopHit || !bChargeHitConfirmed || bRepeatDamageStarted) return;

	bRepeatDamageStarted = true;
	RepeatTarget = Cast<ATerCharacter>(Hit.GetActor());
	InitialChargeHit = Hit;
	RepeatHitVFX = Params.HitVFX;
	RemainingRepeatHits = 4;

	GetWorld()->GetTimerManager().SetTimer(RepeatDamageTimerHandle, this, &ThisClass::ApplyRepeatChargeDamage, 0.1f, true);
}

void UTerGA_SpearWalkerCharge::OnMontageCompleted()
{
	FinishAttack(false);
}

void UTerGA_SpearWalkerCharge::OnMontageCancelled()
{
	FinishAttack(true);
}

void UTerGA_SpearWalkerCharge::FinishAttack(bool bWasCancelled)
{
	if (!IsActive()) return;
	
	const ATerMeleeWalkerCharacter* Enemy = Cast<ATerMeleeWalkerCharacter>(GetAvatarActorFromActorInfo());
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, bWasCancelled);
	
	// 피격으로 취소된 공격이 Enemy_ChargeFailed를 보내 StateTree를 다른 행동으로 전환하는 것을 막기 위함.
	if (IsValid(Enemy))
	{
		if (!Enemy->CombatComponent || Enemy->CombatComponent->IsReacting() || Enemy->CombatComponent->IsDead() || Enemy->bPlayerDead) return;
		
		ATerMeleeWalkerAIController* AI = Enemy->GetMeleeAIController();
		if (IsValid(AI))
		{
			const FGameplayTag EventTag = bWasCancelled ? TerEnemyNativeGameplayTags::Enemy_ChargeFailed : TerEnemyNativeGameplayTags::Enemy_ChargeFinished;
			AI->SendAIEvent(EventTag);
		}
	}
}

void UTerGA_SpearWalkerCharge::BeginChargeFinisher()
{
	// Charge loop 중 이동 완료로 호출 시 1회 실행되도록 제한
	if (!IsActive() || bChargeFinisherStarted) return;
	if (bRepeatDamageStarted && RemainingRepeatHits > 0) return;

	bChargeFinisherStarted = true;

	ATerMeleeWalkerCharacter* Enemy = ActiveEnemy.Get();
	if (!IsValid(Enemy)) return;
	if (IsValid(Enemy->GetMeleeAIController())) Enemy->GetMeleeAIController()->StopChargeMovement();

	UAnimInstance* AnimInstance = ChargeAnimInstance.Get();
	if (!IsValid(AnimInstance))
	{
		OnMontageCancelled();
		return;
	}
	
	// Finish 시 제한된 거리만큼 플레이어에게 이동
	if (IsValid(Enemy->TargetPlayer))
	{
		const FVector FinishStartLoc = Enemy->GetActorLocation();
		const FVector ToPlayer = Enemy->TargetPlayer->GetActorLocation() - FinishStartLoc;
		const float DesiredTravelDist = FMath::Max(0.f, ToPlayer.Size2D() - FinishDistanceOffset);
		const float LimitedTravelDist = FMath::Min(DesiredTravelDist, MaxFinishTravelDistance);
		const FVector LimitedTravelLoc = FinishStartLoc + ToPlayer.GetSafeNormal2D() * LimitedTravelDist;
		Enemy->MotionWarpingComponent->AddOrUpdateWarpTargetFromLocation(TEXT("ChargeFinishTarget"), LimitedTravelLoc);
	}
	
	Enemy->AttackTrace->EndAttack();
	Enemy->AttackTrace->BeginAttack();
	AnimInstance->SetRootMotionMode(ERootMotionMode::RootMotionFromMontagesOnly); // finish 동작에서만 루트모션 활성
	AnimInstance->Montage_JumpToSection(TEXT("ChargeFinish"), Enemy->ReservedAttackMontage);
}

void UTerGA_SpearWalkerCharge::HandlePlayerCombatResolved(const FTerGameplayEffectContext& EffectContext, const FTerCombatHitData& HitData, const FTerDamageResolution& Resolution)
{
	if (!IsActive()) return;
	if (EffectContext.GetOriginalInstigatorAbilitySystemComponent() != GetAbilitySystemComponentFromActorInfo()) return;
	if (Resolution.DefenseResult == ETerDamageDefenseResult::PerfectGuard)
	{
		FinishAttack(false);
		return;
	}
	if (HitData.GetHitId() != TEXT("ChargeLoop")) return;

	const bool bDamageApplied = Resolution.HealthDamage > 0.f || Resolution.RegenerativeArmorDamage > 0.f;
	const bool bUnguardedHit = Resolution.DefenseResult == ETerDamageDefenseResult::None && bDamageApplied;
	const bool bGuardedHit = Resolution.DefenseResult == ETerDamageDefenseResult::Guarded;

	// 회피한 경우 return
	if ((!bUnguardedHit && !bGuardedHit) || Resolution.bKilled) return;

	bRepeatStartedWithGuard = bGuardedHit;
	RepeatReactionStage = HitData.GetReactionStage();
	bChargeHitConfirmed = true;
}

// 연속 타격 처리
void UTerGA_SpearWalkerCharge::ApplyRepeatChargeDamage()
{
	ATerMeleeWalkerCharacter* Enemy = ActiveEnemy.Get();
	AActor* Target = RepeatTarget.Get();
	if (!IsActive() || !IsValid(Enemy) || !IsValid(Target))
	{
		GetWorld()->GetTimerManager().ClearTimer(RepeatDamageTimerHandle);
		FinishAttack(true);
		return;
	}

	// 연속 타격 중 플레이어가 회피(대시)하면 남은 연속 타격을 멈추고 마무리 찌르기로 넘어간다.
	const UAbilitySystemComponent* TargetASC = RepeatTarget->GetAbilitySystemComponent();
	if (TargetASC && TargetASC->HasMatchingGameplayTag(TerPlayerTags::State_Action_Dash))
	{
		RemainingRepeatHits = 0;
		GetWorld()->GetTimerManager().ClearTimer(RepeatDamageTimerHandle);
		BeginChargeFinisher();
		return;
	}

	--RemainingRepeatHits;

	FTerCombatHitDispatchParams Params;
	Params.SourceAbilitySystem = GetAbilitySystemComponentFromActorInfo();
	Params.Target = Target;
	Params.HitResult = InitialChargeHit;
	Params.HitId = TEXT("ChargeRepeat");
	Params.AttackDirection = Target->GetActorLocation() - Enemy->GetActorLocation();
	// 첫타 가드 시 후속타 연속 가드 처리. 첫타 피격 후 가드를 올리면 후속타는 일반 가드로만 막고 돌진은 계속한다.
	Params.bCanBeGuarded = true;
	Params.bNormalGuardOnly = !bRepeatStartedWithGuard;
	Params.FixedDamage = Damage / 5.f;
	Params.PoiseDamage = PoiseDamage / 5.f;
	Params.ReactionStage = RepeatReactionStage;
	Params.HitVFX = RepeatHitVFX;
	Params.AttackVFXActor = Enemy;
	
	FTerCombatHitDispatcher::Dispatch(Params);

	if (!IsActive()) return;

	if (RemainingRepeatHits <= 0)
	{
		GetWorld()->GetTimerManager().ClearTimer(RepeatDamageTimerHandle);
		BeginChargeFinisher();
	}
}

void UTerGA_SpearWalkerCharge::HandleChargeMoveFinished(const FPathFollowingResult& Result)
{
	if (!IsActive()) return;

	ATerMeleeWalkerCharacter* Enemy = ActiveEnemy.Get();
	ATerMeleeWalkerAIController* AI = IsValid(Enemy) ? Enemy->GetMeleeAIController() : nullptr;
	UPathFollowingComponent* PathFollowing = IsValid(AI) ? AI->GetPathFollowingComponent() : nullptr;
	const float DistanceToPlayer = IsValid(Enemy) && IsValid(Enemy->TargetPlayer) ? FVector::Dist2D(Enemy->GetActorLocation(), Enemy->TargetPlayer->GetActorLocation()) : -1.f;
	const int32 ReachedGoal = IsValid(PathFollowing) ? (PathFollowing->DidMoveReachGoal() ? 1 : 0) : -1;

	UE_LOG(LogTemp, Warning, TEXT("[SpearCharge][MoveFinished] Enemy=%s Result=%s Distance=%.1fcm ReachedGoal=%d"), *GetNameSafe(Enemy), *Result.ToString(), DistanceToPlayer, ReachedGoal);

	if (Result.IsSuccess())
	{
		BeginChargeFinisher();
	}
	else
	{
		FinishAttack(true);
	}
}

// Charge 중 과하게 회전하는 경우 루프 중단하고 finish 동작으로 전환
void UTerGA_SpearWalkerCharge::CheckRotationInLoop()
{
	ATerMeleeWalkerCharacter* Enemy = ActiveEnemy.Get();
	if (!IsActive() || !IsValid(Enemy))
	{
		GetWorld()->GetTimerManager().ClearTimer(CheckRotationTimerHandle);
		BeginChargeFinisher();
		return;
	}

	const float CurrentYaw = Enemy->GetActorRotation().Yaw;

	// 최초 플레이어 방향 정렬은 회전 제한에 포함하지 않는다.
	if (!bInitialChargeAlignmentCompleted)
	{
		if (!IsValid(Enemy->TargetPlayer))
		{
			FinishAttack(true);
			return;
		}

		const FVector ToPlayer = Enemy->TargetPlayer->GetActorLocation() - Enemy->GetActorLocation();
		const float TargetYaw = ToPlayer.Rotation().Yaw;
		const float AlignmentError = FMath::Abs(FMath::FindDeltaAngleDegrees(CurrentYaw, TargetYaw));

		PrevYawInLoop = CurrentYaw;
		AccumulatedYawInLoop = 0.f;
		bInitialChargeAlignmentCompleted = AlignmentError <= 15.f;
		return;
	}

	// 초기 정렬 이후의 회전부터 기존 제한을 적용한다.
	AccumulatedYawInLoop += FMath::Abs(FMath::FindDeltaAngleDegrees(PrevYawInLoop, CurrentYaw));
	PrevYawInLoop = CurrentYaw;

	if (AccumulatedYawInLoop >= MaxYawRotationAngleInLoop)
	{
		GetWorld()->GetTimerManager().ClearTimer(CheckRotationTimerHandle);
		BeginChargeFinisher();
	}
	else
	{
		AccumulatedYawInLoop = 0.f;
	}
}
