#include "TerGameplayAbility_Attack.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Character/TerCharacter.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Player/Combat/AttackTrace/TerAttackTraceComponent.h"
#include "Player/Combat/Combo/TerComboComponent.h"
#include "Player/Combat/Data/TerAttackMotionData.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#include "Player/TerPlayerState.h"
#include "Player/TerPlayerTags.h"
#include "TimerManager.h"

UTerGameplayAbility_Attack::UTerGameplayAbility_Attack()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalOnly;
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Dash);
}

bool UTerGameplayAbility_Attack::CanActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags,
	const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}
	const AActor* Avatar = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	const UTerComboComponent* Combo = Avatar ? Avatar->FindComponentByClass<UTerComboComponent>() : nullptr;
	return Combo && !Combo->IsAttacking();
}

void UTerGameplayAbility_Attack::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	AActor* Avatar = ActorInfo->AvatarActor.Get();
	UTerComboComponent* Combo = Avatar ? Avatar->FindComponentByClass<UTerComboComponent>() : nullptr;
	const ATerPlayerState* PlayerState = Cast<ATerPlayerState>(ActorInfo->OwnerActor.Get());
	const FTerPlayerSpec* PlayerSpec = PlayerState ? &PlayerState->GetPlayerSpec() : nullptr;
	const FGameplayTag AttackTag = Combo ? Combo->ResolveAttack(AttackInput) : FGameplayTag();
	const UTerAttackMotionData* AttackData = PlayerSpec ? PlayerSpec->GetAttackData(AttackTag) : nullptr;
	if (!Combo || !AttackData || !AttackData->Montage ||
		!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ActiveCombo = Combo;
	Combo->OnTransitionReady.AddUObject(this, &ThisClass::OnTransitionReady);
	Combo->OnCanMove.AddUObject(this, &ThisClass::OnCanMove);
	Combo->OnMovementRequested.AddUObject(this, &ThisClass::OnMontageCancelled);
	Combo->BeginAttack(AttackInput);
	if (!IsActive() || ActiveCombo.Get() != Combo)
	{
		return;
	}
	if (ATerCharacter* Character = Cast<ATerCharacter>(Avatar))
	{
		Character->GetTerCharacterMovement()->BeginAttackRotation();
	}
	UAbilityTask_PlayMontageAndWait* Task = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this, NAME_None, AttackData->Montage, 1.0f, NAME_None, true, 1.0f, 0.0f, true);
	Task->OnCompleted.AddDynamic(this, &ThisClass::OnMontageCompleted);
	Task->OnInterrupted.AddDynamic(this, &ThisClass::OnMontageCancelled);
	Task->OnCancelled.AddDynamic(this, &ThisClass::OnMontageCancelled);
	Task->ReadyForActivation();
	if (!IsActive() || ActiveCombo.Get() != Combo)
	{
		return;
	}
	UAnimInstance* AnimInstance = ActorInfo->GetAnimInstance();
	FAnimMontageInstance* MontageInstance = AnimInstance ? AnimInstance->GetActiveInstanceForMontage(AttackData->Montage) : nullptr;
	if (!MontageInstance)
	{
		OnMontageCancelled();
		return;
	}
	// Hold only this playback instance; the shared montage asset is unchanged.
	MontageInstance->bEnableAutoBlendOut = false;
	GetWorld()->GetTimerManager().SetTimer(MontageEndTimer, this, &ThisClass::CheckMontageEnd, 0.02f, true);
}

void UTerGameplayAbility_Attack::EndAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility, bool bWasCancelled)
{
	if (!IsEndAbilityValid(Handle, ActorInfo))
	{
		return;
	}
	if (ScopeLockCount > 0)
	{
		WaitingToExecute.Add(FPostLockDelegate::CreateUObject(this, &ThisClass::EndAbility,
			Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled));
		return;
	}

	UTerComboComponent* Combo = ActiveCombo.Get();
	ActiveCombo.Reset();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(MontageEndTimer);
	}
	if (Combo)
	{
		if (ATerCharacter* Character = Cast<ATerCharacter>(Combo->GetOwner()))
		{
			Character->GetTerCharacterMovement()->EndAttackRotation();
		}
		Combo->OnTransitionReady.RemoveAll(this);
		Combo->OnCanMove.RemoveAll(this);
		Combo->OnMovementRequested.RemoveAll(this);
		if (UTerAttackTraceComponent* Trace = Combo->GetOwner()->FindComponentByClass<UTerAttackTraceComponent>())
		{
			Trace->EndTrace();
		}
	}
	UAbilitySystemComponent* AbilitySystem = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
	const FGameplayAbilitySpecHandle NextAbility = Combo ? Combo->FinishAttack(bWasCancelled) : FGameplayAbilitySpecHandle();
	if (AbilitySystem && NextAbility.IsValid())
	{
		AbilitySystem->TryActivateAbility(NextAbility);
		if (!Combo->IsAttacking())
		{
			Combo->ResetCombo();
		}
	}
}

void UTerGameplayAbility_Attack::OnTransitionReady()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UTerGameplayAbility_Attack::OnCanMove()
{
	const ATerCharacter* Character = Cast<ATerCharacter>(GetAvatarActorFromActorInfo());
	const UTerCharacterMovementComponent* Movement = Character ? Character->GetTerCharacterMovement() : nullptr;
	if (Movement && Movement->HasMovementInput())
	{
		if (UTerComboComponent* Combo = ActiveCombo.Get())
		{
			Combo->RequestMovement();
		}
	}
}

void UTerGameplayAbility_Attack::CheckMontageEnd()
{
	UTerComboComponent* Combo = ActiveCombo.Get();
	UAnimInstance* AnimInstance = CurrentActorInfo ? CurrentActorInfo->GetAnimInstance() : nullptr;
	FAnimMontageInstance* Instance = AnimInstance ? AnimInstance->GetActiveInstanceForMontage(GetCurrentMontage()) : nullptr;
	if (!Combo || !Combo->IsAttacking() || !Instance || Instance->IsStopped())
	{
		OnMontageCancelled();
		return;
	}
	if (Instance->IsPlaying())
	{
		return;
	}
	GetWorld()->GetTimerManager().ClearTimer(MontageEndTimer);
	OnMontageCompleted();
}

void UTerGameplayAbility_Attack::OnMontageCompleted()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UTerGameplayAbility_Attack::OnMontageCancelled()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}
