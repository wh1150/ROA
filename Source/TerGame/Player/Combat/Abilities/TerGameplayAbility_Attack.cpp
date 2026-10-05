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
#include "Player/Component/TerWeaponPresentationComponent.h"
#include "Player/TerPlayerState.h"
#include "Player/TerPlayerTags.h"
#include "TimerManager.h"
#include "Items/TerItemTags.h"
#include "TerLogChannels.h"

namespace
{
	ETerEquipmentSlot ResolveEquipmentSlot(const FGameplayTag AttackTag)
	{
		if (AttackTag.MatchesTag(TerItemTags::Equipment_Katana))
		{
			return ETerEquipmentSlot::Katana;
		}
		if (AttackTag.MatchesTag(TerItemTags::Equipment_GreatSword))
		{
			return ETerEquipmentSlot::GreatSword;
		}
		return ETerEquipmentSlot::None;
	}

	FGameplayTag GetRequiredEquippedTag(const ETerEquipmentSlot EquipmentSlot)
	{
		switch (EquipmentSlot)
		{
		case ETerEquipmentSlot::Katana:
			return TerItemTags::Equipment_Equipped_Katana;
		case ETerEquipmentSlot::GreatSword:
			return TerItemTags::Equipment_Equipped_GreatSword;
		default:
			return FGameplayTag();
		}
	}

	bool SetWeaponPresentationState(
		AActor* Avatar,
		const ETerEquipmentSlot EquipmentSlot,
		const ETerWeaponPresentationState PresentationState)
	{
		if (EquipmentSlot == ETerEquipmentSlot::None)
		{
			return false;
		}

		UTerWeaponPresentationComponent* Presentation = Avatar
			? Avatar->FindComponentByClass<UTerWeaponPresentationComponent>()
			: nullptr;
		return Presentation && Presentation->SetWeaponPresentationState(EquipmentSlot, PresentationState);
	}
}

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
	if (!Combo || Combo->IsAttacking())
	{
		return false;
	}
	const FGameplayTag AttackTag = Combo->ResolveAttack(AttackInput);
	const FGameplayTag RequiredEquippedTag = GetRequiredEquippedTag(ResolveEquipmentSlot(AttackTag));
	const UAbilitySystemComponent* AbilitySystem = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	return RequiredEquippedTag.IsValid() && AbilitySystem && AbilitySystem->HasMatchingGameplayTag(RequiredEquippedTag);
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
	const ETerEquipmentSlot EquipmentSlot = ResolveEquipmentSlot(AttackTag);
	const UTerAttackMotionData* AttackData = PlayerSpec ? PlayerSpec->GetAttackData(AttackTag) : nullptr;
	if (!Combo || !AttackData || !AttackData->Montage || EquipmentSlot == ETerEquipmentSlot::None ||
		!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ActiveCombo = Combo;
	ActiveEquipmentSlot = EquipmentSlot;
	Combo->OnTransitionReady.AddUObject(this, &ThisClass::OnTransitionReady);
	Combo->OnCanMove.AddUObject(this, &ThisClass::OnCanMove);
	Combo->OnMovementRequested.AddUObject(this, &ThisClass::OnMontageCancelled);
	Combo->BeginAttack(AttackInput);
	if (!IsActive() || ActiveCombo.Get() != Combo)
	{
		return;
	}
	if (!SetWeaponPresentationState(Avatar, EquipmentSlot, ETerWeaponPresentationState::Action))
	{
		UE_LOG(LogTer, Verbose, TEXT("Could not set weapon presentation to Action for '%s'."), *AttackTag.ToString());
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

	const ETerEquipmentSlot EquipmentSlot = ActiveEquipmentSlot;
	ActiveEquipmentSlot = ETerEquipmentSlot::None;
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
	const bool bHandoffSucceeded = Combo && AbilitySystem && NextAbility.IsValid() &&
		AbilitySystem->TryActivateAbility(NextAbility) && Combo->IsAttacking();
	if (Combo && NextAbility.IsValid() && !bHandoffSucceeded)
	{
		Combo->ResetCombo();
	}
	if (!bHandoffSucceeded)
	{
		AActor* Avatar = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
		SetWeaponPresentationState(Avatar, EquipmentSlot, ETerWeaponPresentationState::Stowed);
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
