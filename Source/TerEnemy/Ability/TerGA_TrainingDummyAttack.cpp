#include "TerGA_TrainingDummyAttack.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "AI/Combat/TerAIAttackTraceComponent.h"
#include "Character/TerTrainingDummyCharacter.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Combat/TerEnemyCombatComponent.h"

UTerGA_TrainingDummyAttack::UTerGA_TrainingDummyAttack()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Reacting);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Dead);
}

void UTerGA_TrainingDummyAttack::AbortTrainingAttack()
{
	if (IsActive())
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UTerGA_TrainingDummyAttack::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	ATerTrainingDummyCharacter* Dummy = Cast<ATerTrainingDummyCharacter>(GetAvatarActorFromActorInfo());
	UAnimMontage* Montage = IsValid(Dummy) ? Dummy->GetPendingTrainingMontage() : nullptr;
	if (!Montage || !IsValid(Dummy->AttackTrace) || !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ActiveDummy = Dummy;
	Dummy->AttackTrace->OnTraceHit.AddUniqueDynamic(this, &ThisClass::HandleAttackTraceHit);
	Dummy->AttackTrace->BeginAttack();

	UAbilityTask_PlayMontageAndWait* Task = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this, NAME_None, Montage, 1.f, NAME_None, true, 1.f, 0.f, true);
	Task->OnCompleted.AddDynamic(this, &ThisClass::OnMontageCompleted);
	Task->OnInterrupted.AddDynamic(this, &ThisClass::OnMontageCancelled);
	Task->OnCancelled.AddDynamic(this, &ThisClass::OnMontageCancelled);
	Task->ReadyForActivation();
}

void UTerGA_TrainingDummyAttack::EndAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility, bool bWasCancelled)
{
	if (!IsActive())
	{
		return;
	}
	ATerTrainingDummyCharacter* Dummy = Cast<ATerTrainingDummyCharacter>(GetAvatarActorFromActorInfo());
	if (ATerTrainingDummyCharacter* Active = ActiveDummy.Get())
	{
		Active->AttackTrace->OnTraceHit.RemoveDynamic(this, &ThisClass::HandleAttackTraceHit);
		Active->AttackTrace->EndAttack();
		Active->CombatComponent->NotifyAttackEnd();
	}
	ActiveDummy.Reset();
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
	// Broadcast after the spec is inactive so listeners see an idle dummy and may start the next attempt.
	if (IsValid(Dummy))
	{
		Dummy->NotifyTrainingAttackEnded(bWasCancelled);
	}
}

void UTerGA_TrainingDummyAttack::HandleAttackTraceHit(const FHitResult& Hit, FName HitId, bool bCanBeGuarded,
	FGameplayTag ReactionStageOverride)
{
	ATerTrainingDummyCharacter* Dummy = ActiveDummy.Get();
	if (!IsValid(Dummy) || !IsValid(Hit.GetActor()))
	{
		return;
	}
	FTerCombatHitDispatchParams Params;
	Params.SourceAbilitySystem = GetAbilitySystemComponentFromActorInfo();
	Params.Target = Hit.GetActor();
	Params.HitResult = Hit;
	Params.HitId = HitId;
	Params.AttackDirection = Hit.GetActor()->GetActorLocation() - Dummy->GetActorLocation();
	Params.bCanBeGuarded = bCanBeGuarded;
	Params.AttackTag = Dummy->AttackTrace->GetActiveAttackTag();
	Params.HitVFX = Dummy->AttackTrace->GetHitVFX();
	Params.AttackVFXActor = Dummy;
	Params.ReactionStage = ReactionStageOverride;
	// D119: health damage is opt-in; poise damage keeps the hit alive for defense judgement.
	Params.FixedDamage = Dummy->GetTrainingHealthDamage();
	Params.PoiseDamage = Dummy->GetTrainingPoiseDamage();
	FTerCombatHitDispatcher::Dispatch(Params);
}

void UTerGA_TrainingDummyAttack::OnMontageCompleted()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UTerGA_TrainingDummyAttack::OnMontageCancelled()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}
