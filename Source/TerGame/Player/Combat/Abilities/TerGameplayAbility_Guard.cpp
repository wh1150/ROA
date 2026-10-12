#include "TerGameplayAbility_Guard.h"
#include "TransformMotion/TerPresentationActor.h"
#include "Combat/Component/TerGuardEffectComponent.h"

#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Character/TerCharacter.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Items/Fragment/TerItemFragment_AnimationData.h"
#include "Items/TerItemDefinition.h"
#include "Player/Combat/Combo/TerComboComponent.h"
#include "Player/Combat/Data/TerGuardMotionData.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#include "Player/Component/TerEquipmentManagerComponent.h"
#include "Player/Component/TerWeaponPresentationComponent.h"
#include "Player/TerPlayerState.h"
#include "Player/TerPlayerTags.h"

UTerGameplayAbility_Guard::UTerGameplayAbility_Guard()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalOnly;
	SetAssetTags(FGameplayTagContainer(TerPlayerTags::State_Action_Guard));
	ActivationOwnedTags.AddTag(TerPlayerTags::State_Action_Guard);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Dash);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Reacting);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Dead);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_GuardStun);
}

bool UTerGameplayAbility_Guard::CanActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags,
	const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}
	const ATerCharacter* Character = Cast<ATerCharacter>(ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr);
	const UTerCharacterMovementComponent* Movement = Character ? Character->GetTerCharacterMovement() : nullptr;
	const UTerComboComponent* Combo = Character ? Character->GetComboComponent() : nullptr;
	ETerEquipmentSlot EquipmentSlot = ETerEquipmentSlot::None;
	return Movement && Movement->IsMovingOnGround() && !Movement->IsDashing() && Combo && Combo->CanDash() &&
		Character->GetCombatComponent() && ResolveGuardMotion(ActorInfo, EquipmentSlot);
}

void UTerGameplayAbility_Guard::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	ATerCharacter* Character = Cast<ATerCharacter>(ActorInfo->AvatarActor.Get());
	UTerComboComponent* Combo = Character ? Character->GetComboComponent() : nullptr;
	UTerCombatComponent* Combat = Character ? Character->GetCombatComponent() : nullptr;
	UAnimInstance* AnimInstance = ActorInfo->GetAnimInstance();
	ETerEquipmentSlot EquipmentSlot = ETerEquipmentSlot::None;
	const UTerGuardMotionData* GuardMotion = ResolveGuardMotion(ActorInfo, EquipmentSlot);
	if (!Combo || !Combat || !AnimInstance || !GuardMotion || !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	if (!Combo->RequestGuard())
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	if (!IsActive())
	{
		return;
	}

	ActiveCombat = Combat;
	GuardAnimInstance = AnimInstance;
	ActiveGuardMotion = GuardMotion;
	ActiveEquipmentSlot = EquipmentSlot;
	// Guard reactions play this weapon's motions; monsters keep their component montages.
	Combat->SetReactionMontageOverride(ETerCombatReaction::PerfectGuard, GuardMotion->PerfectGuardMontage);
	Combat->SetReactionMontageOverride(ETerCombatReaction::GuardHit, GuardMotion->GuardHitMontage);
	Combat->OnReactionRequested.AddUniqueDynamic(this, &ThisClass::HandleCombatReaction);
	Combat->OnReactionFinished.AddUniqueDynamic(this, &ThisClass::HandleCombatReactionFinished);
	if (UTerWeaponPresentationComponent* Presentation = Character->FindComponentByClass<UTerWeaponPresentationComponent>())
	{
		Presentation->SetWeaponActionState(EquipmentSlot, GuardMotion->ActionSocketName, GuardMotion->ActionRelativeTransform);
	}
	EnterGuard(true);
}

void UTerGameplayAbility_Guard::EndAbility(const FGameplayAbilitySpecHandle Handle,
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

	SetGuarding(false);
	if (UTerCombatComponent* Combat = ActiveCombat.Get())
	{
		Combat->OnReactionRequested.RemoveDynamic(this, &ThisClass::HandleCombatReaction);
		Combat->OnReactionFinished.RemoveDynamic(this, &ThisClass::HandleCombatReactionFinished);
		Combat->StopGuardReaction();
		Combat->ClearStateWindows(TerCombatGameplayTags::State_GuardRecovery);
		Combat->SetReactionMontageOverride(ETerCombatReaction::PerfectGuard, nullptr);
		Combat->SetReactionMontageOverride(ETerCombatReaction::GuardHit, nullptr);
	}
	UAnimInstance* AnimInstance = GuardAnimInstance.Get();
	if (const UTerGuardMotionData* GuardMotion = ActiveGuardMotion; AnimInstance && GuardMotion)
	{
		for (UAnimMontage* Montage : { GuardMotion->StartMontage.Get(), GuardMotion->EndMontage.Get() })
		{
			if (Montage && AnimInstance->Montage_IsActive(Montage))
			{
				AnimInstance->Montage_Stop(Montage->BlendOut.GetBlendTime(), Montage);
			}
		}
	}
	AActor* Avatar = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	if (UTerWeaponPresentationComponent* Presentation = Avatar
		? Avatar->FindComponentByClass<UTerWeaponPresentationComponent>()
		: nullptr; Presentation && ActiveEquipmentSlot != ETerEquipmentSlot::None)
	{
		Presentation->SetWeaponPresentationState(ActiveEquipmentSlot, ETerWeaponPresentationState::Stowed);
	}

	ActiveCombat.Reset();
	GuardAnimInstance.Reset();
	ActiveGuardMotion = nullptr;
	ActiveEquipmentSlot = ETerEquipmentSlot::None;
	bReleasing = false;
	bReleasePending = false;
	bRecentPerfectGuard = false;
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UTerGameplayAbility_Guard::InputPressed(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo)
{
	if (bReleasePending)
	{
		bReleasePending = false;
		return;
	}
	if (!bReleasing)
	{
		return;
	}

	// Inside the end motion's recovery window guard resumes without a new Perfect Guard window,
	// unless the last guard was a Perfect Guard.
	const UAbilitySystemComponent* AbilitySystem = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	const bool bResume = !bRecentPerfectGuard && AbilitySystem &&
		AbilitySystem->HasMatchingGameplayTag(TerCombatGameplayTags::State_GuardRecovery);
	EnterGuard(!bResume);
}

void UTerGameplayAbility_Guard::InputReleased(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo)
{
	if (bGuarding)
	{
		ReleaseGuard();
	}
}

const UTerGuardMotionData* UTerGameplayAbility_Guard::ResolveGuardMotion(
	const FGameplayAbilityActorInfo* ActorInfo,
	ETerEquipmentSlot& OutEquipmentSlot)
{
	OutEquipmentSlot = ETerEquipmentSlot::None;
	const ATerPlayerState* PlayerState = Cast<ATerPlayerState>(ActorInfo ? ActorInfo->OwnerActor.Get() : nullptr);
	const UTerEquipmentManagerComponent* Equipment = PlayerState ? PlayerState->GetEquipmentManagerComponent() : nullptr;
	const AActor* Avatar = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	const UTerComboComponent* Combo = Avatar ? Avatar->FindComponentByClass<UTerComboComponent>() : nullptr;
	if (!Equipment)
	{
		return nullptr;
	}

	const ETerEquipmentSlot PreferredSlot = Combo && Combo->GetLastAttackEquipmentSlot() != ETerEquipmentSlot::None
		? Combo->GetLastAttackEquipmentSlot()
		: ETerEquipmentSlot::Katana;
	const ETerEquipmentSlot FallbackSlot = PreferredSlot == ETerEquipmentSlot::Katana
		? ETerEquipmentSlot::GreatSword
		: ETerEquipmentSlot::Katana;
	for (const ETerEquipmentSlot EquipmentSlot : { PreferredSlot, FallbackSlot })
	{
		const UTerItemDefinition* ItemDefinition = Equipment->GetItemDefinition(EquipmentSlot);
		const UTerItemFragment_AnimationData* AnimationData = ItemDefinition
			? ItemDefinition->FindFragment<UTerItemFragment_AnimationData>()
			: nullptr;
		const UTerGuardMotionData* GuardMotion = AnimationData ? AnimationData->GuardMotionData.Get() : nullptr;
		if (GuardMotion && GuardMotion->StartMontage && GuardMotion->EndMontage)
		{
			OutEquipmentSlot = EquipmentSlot;
			return GuardMotion;
		}
	}
	return nullptr;
}

void UTerGameplayAbility_Guard::EnterGuard(const bool bPlayStartMontage)
{
	bReleasing = false;
	bReleasePending = false;
	if (bPlayStartMontage)
	{
		bRecentPerfectGuard = false;
	}
	if (UTerCombatComponent* Combat = ActiveCombat.Get())
	{
		Combat->ClearStateWindows(TerCombatGameplayTags::State_GuardRecovery);
	}
	SetGuarding(true);

	UAnimInstance* AnimInstance = GuardAnimInstance.Get();
	const UTerGuardMotionData* GuardMotion = ActiveGuardMotion;
	if (!AnimInstance || !GuardMotion)
	{
		return;
	}
	if (bPlayStartMontage)
	{
		AnimInstance->Montage_Play(GuardMotion->StartMontage);
	}
	else if (AnimInstance->Montage_IsActive(GuardMotion->EndMontage))
	{
		// The AnimBP guard pose takes over as the end motion blends out.
		AnimInstance->Montage_Stop(GuardMotion->EndMontage->BlendOut.GetBlendTime(), GuardMotion->EndMontage);
	}
}

void UTerGameplayAbility_Guard::ReleaseGuard()
{
	UTerCombatComponent* Combat = ActiveCombat.Get();
	if (Combat && Combat->GetActiveGuardReaction() == ETerCombatReaction::GuardHit)
	{
		// Guard stun finishes first; HandleCombatReactionFinished releases afterwards.
		bReleasePending = true;
		return;
	}

	bReleasePending = false;
	if (Combat)
	{
		Combat->StopGuardReaction();
	}
	SetGuarding(false);
	bReleasing = true;

	UAnimInstance* AnimInstance = GuardAnimInstance.Get();
	UAnimMontage* EndMontage = ActiveGuardMotion ? ActiveGuardMotion->EndMontage.Get() : nullptr;
	if (!AnimInstance || !EndMontage || AnimInstance->Montage_Play(EndMontage) <= 0.0f)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
		return;
	}
	FOnMontageEnded EndDelegate;
	EndDelegate.BindUObject(this, &ThisClass::HandleEndMontageEnded);
	AnimInstance->Montage_SetEndDelegate(EndDelegate, EndMontage);
}

void UTerGameplayAbility_Guard::SetGuarding(const bool bEnable)
{
	if (bGuarding == bEnable)
	{
		return;
	}

	bGuarding = bEnable;
	if (UAbilitySystemComponent* AbilitySystem = GetAbilitySystemComponentFromActorInfo())
	{
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Guarding, bEnable ? 1 : 0);
	}
	if (const ATerCharacter* Character = Cast<ATerCharacter>(GetAvatarActorFromActorInfo()))
	{
		Character->GetTerCharacterMovement()->SetGuardMovement(bEnable);
	}
	if (!bEnable)
	{
		if (UTerCombatComponent* Combat = ActiveCombat.Get())
		{
			Combat->ClearStateWindows(TerCombatGameplayTags::State_PerfectGuard);
		}
	}
}

void UTerGameplayAbility_Guard::HandleCombatReaction(const ETerCombatReaction Reaction, const FVector AttackDirection)
{
	if (Reaction == ETerCombatReaction::PerfectGuard)
	{
		bRecentPerfectGuard = true;
	}
	if (Reaction != ETerCombatReaction::GuardHit && Reaction != ETerCombatReaction::PerfectGuard)
	{
		return;
	}

	AActor* Avatar = GetAvatarActorFromActorInfo();
	const UTerWeaponPresentationComponent* Presentation = Avatar
		? Avatar->FindComponentByClass<UTerWeaponPresentationComponent>()
		: nullptr;
	const ATerPresentationActor* Weapon = Presentation ? Presentation->GetPresentedActor(ActiveEquipmentSlot) : nullptr;
	UTerGuardEffectComponent* GuardEffect = Weapon ? Weapon->FindComponentByClass<UTerGuardEffectComponent>() : nullptr;
	if (GuardEffect)
	{
		GuardEffect->PlayGuardEffect(Reaction == ETerCombatReaction::PerfectGuard, Avatar->GetActorRotation());
	}
}

void UTerGameplayAbility_Guard::HandleCombatReactionFinished(const ETerCombatReaction Reaction)
{
	if (Reaction == ETerCombatReaction::GuardHit && bReleasePending)
	{
		ReleaseGuard();
	}
}

void UTerGameplayAbility_Guard::HandleEndMontageEnded(UAnimMontage* Montage, const bool bInterrupted)
{
	if (!bReleasing || !ActiveGuardMotion || Montage != ActiveGuardMotion->EndMontage)
	{
		return;
	}
	// A quick re-release replays the end motion and interrupts its previous instance.
	if (bInterrupted && GuardAnimInstance.IsValid() && GuardAnimInstance->Montage_IsActive(Montage))
	{
		return;
	}
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}
