#include "TerGA_MeleeWalkerAttack.h"
#include "Character/TerMeleeWalkerCharacter.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "AI/Combat/TerAIAttackTraceComponent.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Combat/TerCombatGameplayTags.h"
#include "MotionWarpingComponent.h"
#include "Controller/TerWalkerAIController.h"
#include "Common/TerEnemyNativeGameplayTags.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Combat/TerEnemyCombatComponent.h"
#include "Character/TerCharacter.h"
#include "Squad/MeleeSquad/TerMeleeSquadSubsystem.h"
#include "Common/TerWeaponAirTrailComponent.h"
#include "AbilitySystem/TerAbilitySystemComponent.h"

UTerGA_MeleeWalkerAttack::UTerGA_MeleeWalkerAttack()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
	
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Reacting);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Dead);
}

bool UTerGA_MeleeWalkerAttack::EndComboAttack()
{
	if (!IsActive()) return false;

	bContinuingCombo = true;
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	return true;
}

void UTerGA_MeleeWalkerAttack::SetAttackDamage(float InWeakDamage, float InWeakPoiseDamage, float InStrongDamage, float InStrongPoiseDamage)
{
	WeakDamage = InWeakDamage;
	WeakPoiseDamage = InWeakPoiseDamage;
	StrongDamage = InStrongDamage;
	StrongPoiseDamage = InStrongPoiseDamage;
}

void UTerGA_MeleeWalkerAttack::AbortAttackGA()
{
	if (!IsActive()) return;
	FinishAttack(true);
}

void UTerGA_MeleeWalkerAttack::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	
	bContinuingCombo = false;
	bAnimStarted = false;
	
	ATerMeleeWalkerCharacter* Enemy = Cast<ATerMeleeWalkerCharacter>(GetAvatarActorFromActorInfo());
	if (!IsValid(Enemy) || !CommitAbility(Handle, ActorInfo, ActivationInfo) || !Enemy->SetAttackWarpTarget())
	{
		OnMontageCancelled();
		return;
	}
	
	ActiveEnemy = Enemy;
	Enemy->GetCharacterMovement()->bUseControllerDesiredRotation = false;
	Enemy->AttackTrace->OnTraceHit.AddUniqueDynamic(this, &ThisClass::HandleAttackTraceHit);
	Enemy->AttackTrace->BeginAttack();
	
	// 호밍
	Enemy->MotionWarpingComponent->AddOrUpdateWarpTargetFromComponent(TEXT("HomingTarget"), 
		Enemy->TargetPlayer->GetRootComponent(), NAME_None, true, 
		EWarpTargetLocationOffsetDirection::TargetsForwardVector, FVector::ZeroVector, FRotator::ZeroRotator);
	
	UAbilityTask_PlayMontageAndWait* Task = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this, NAME_None, Enemy->ReservedAttackMontage, 1.f, NAME_None, 
		true, 1.f, 0.f, true);
	
	Task->OnCompleted.AddDynamic(this, &ThisClass::OnMontageCompleted);
	Task->OnInterrupted.AddDynamic(this, &ThisClass::OnMontageCancelled);
	Task->OnCancelled.AddDynamic(this, &ThisClass::OnMontageCancelled);

	// 태스크 생성에도 같은 AttackMontage를 전달
	UAnimMontage* AttackMontage = Enemy->ReservedAttackMontage.Get();

	// 기존 몽타주 태스크 생성 및 콜백 연결
	Task->ReadyForActivation();

	if (!IsActive()) return;

	// 애니메이션이 실제로 시작되었는지 bAnimStarted에 기록 -> EndAbility에서 LastAttackEndTime 갱신에 사용.
	const UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	bAnimStarted = ASC && ASC->GetAnimatingAbility() == this && ASC->GetCurrentMontage() == AttackMontage;
}

void UTerGA_MeleeWalkerAttack::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (!IsActive()) return;
	
	if (IsValid(ActiveEnemy.Get()))
	{
		ActiveEnemy->AttackTrace->OnTraceHit.RemoveDynamic(this, &ThisClass::HandleAttackTraceHit);
		ActiveEnemy->AttackTrace->EndAttack();
		ActiveEnemy->WeaponAirTrail->StopTrail();
		ActiveEnemy->GetCharacterMovement()->bUseControllerDesiredRotation = true;
		ActiveEnemy->CombatComponent->NotifyAttackEnd();

	}
	ActiveEnemy.Reset();
	
	// ActivateAbility의 valid 체크때문에 ActiveEnemy 설정 전에 EndAbility 실행 가능성 있으므로 따로 얻는다. 
	ATerMeleeWalkerCharacter* Enemy = Cast<ATerMeleeWalkerCharacter>(GetAvatarActorFromActorInfo());
	if (IsValid(Enemy))
	{
		// 공격권 반환
		if (!bContinuingCombo)
		{
			Enemy->CurrentAttackComboCount = 0; // 콤보 수 초기화
			
			// 공격 애니메이션이 시작되었을 때만 LastAttackEndTime 갱신
			if (bAnimStarted) Enemy->LastAttackEndTime = GetWorld()->GetTimeSeconds();
			if (UTerMeleeSquadSubsystem* SquadSubsystem = Enemy->GetMeleeSquadSubsystem())
			{
				SquadSubsystem->ReleaseAttackToken(Enemy);
			}
		}
	}
	
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UTerGA_MeleeWalkerAttack::HandleAttackTraceHit(const FHitResult& Hit, FName HitId, bool bCanBeGuarded, FGameplayTag ReactionStageOverride)
{
	ATerMeleeWalkerCharacter* Enemy = Cast<ATerMeleeWalkerCharacter>(GetAvatarActorFromActorInfo());
	if (!IsValid(Enemy) || !IsValid(Hit.GetActor())) return;
	if (Hit.GetActor()->IsA<ATerWalkerCharacter>()) return;   // Walker끼리는 피격되지 않는다
	
	FTerCombatHitDispatchParams Params;
	Params.SourceAbilitySystem = GetAbilitySystemComponentFromActorInfo();
	Params.Target = Hit.GetActor();
	Params.HitResult = Hit;
	Params.HitId = HitId;
	Params.AttackDirection = Enemy ? Hit.GetActor()->GetActorLocation() - Enemy->GetActorLocation() : FVector::ZeroVector;
	Params.bCanBeGuarded = bCanBeGuarded;
	Params.AttackTag = Enemy && Enemy->AttackTrace ? Enemy->AttackTrace->GetActiveAttackTag() : FGameplayTag();
	Params.HitVFX = Enemy->AttackTrace ? Enemy->AttackTrace->GetHitVFX() : FTerHitVFXRequest();
	Params.AttackVFXActor = Enemy;
	Params.ReactionStage = ReactionStageOverride;
	if (Enemy->IsStrongAttackActive())
	{
		Params.FixedDamage = StrongDamage;
		Params.PoiseDamage = StrongPoiseDamage;
	}
	else
	{
		Params.FixedDamage = WeakDamage;
		Params.PoiseDamage = WeakPoiseDamage;
	}
	FTerCombatHitDispatcher::Dispatch(Params);
}

void UTerGA_MeleeWalkerAttack::OnMontageCompleted()
{
	FinishAttack(false);
}

void UTerGA_MeleeWalkerAttack::OnMontageCancelled()
{
	FinishAttack(true);
}

void UTerGA_MeleeWalkerAttack::FinishAttack(bool bWasCancelled)
{
	if (!IsActive()) return;
	
	ATerMeleeWalkerCharacter* Enemy = Cast<ATerMeleeWalkerCharacter>(GetAvatarActorFromActorInfo());
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, bWasCancelled);
	
	// 피격으로 취소된 공격이 Enemy_AttackFailed를 보내 StateTree를 다른 행동으로 전환하는 것을 막기 위함.
	if (IsValid(Enemy))
	{
		if (!Enemy->CombatComponent || Enemy->CombatComponent->IsReacting() || Enemy->CombatComponent->IsDead() || Enemy->bPlayerDead) return;
		
		ATerWalkerAIController* AI = Enemy->AIController;
		if (IsValid(AI))
		{
			const FGameplayTag EventTag = bWasCancelled ? TerEnemyNativeGameplayTags::Enemy_AttackFailed : TerEnemyNativeGameplayTags::Enemy_AttackFinished;
			AI->SendAIEvent(EventTag);
		}
	}
}
