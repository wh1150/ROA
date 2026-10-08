#include "TerGameplayAbility_Attack.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Character/TerCharacter.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Player/Combat/AttackTrace/TerAttackTraceComponent.h"
#include "Player/Combat/AttackArea/TerAttackAreaComponent.h"
#include "Player/Combat/Combo/TerComboComponent.h"
#include "Player/Combat/Data/TerAttackMotionData.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#if !UE_BUILD_SHIPPING
#include "Player/Component/TerPlayerDebugComponent.h"
#endif
#include "Player/Component/TerWeaponPresentationComponent.h"
#include "Player/TerPlayerState.h"
#include "AbilitySystem/TerPlayerAttributeSet.h"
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
		const ETerWeaponPresentationState PresentationState,
		const UTerAttackMotionData* AttackMotion = nullptr)
	{
		if (EquipmentSlot == ETerEquipmentSlot::None)
		{
			return false;
		}

		UTerWeaponPresentationComponent* Presentation = Avatar
			? Avatar->FindComponentByClass<UTerWeaponPresentationComponent>()
			: nullptr;
		return Presentation && Presentation->SetWeaponPresentationState(EquipmentSlot, PresentationState, AttackMotion);
	}
}

UTerGameplayAbility_Attack::UTerGameplayAbility_Attack()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalOnly;
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Dash);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Reacting);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Dead);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_GuardStun);
	CancelAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_Guard);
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
	const ATerCharacter* Character = Cast<ATerCharacter>(Avatar);
	const UTerCharacterMovementComponent* Movement = Character ? Character->GetTerCharacterMovement() : nullptr;
	const UTerComboComponent* Combo = Avatar ? Avatar->FindComponentByClass<UTerComboComponent>() : nullptr;
	if (!Combo || Combo->IsAttacking())
	{
		return false;
	}
	const FGameplayTag AttackTag = Combo->ResolveAttack(AttackInput);
	const FGameplayTag RequiredEquippedTag = GetRequiredEquippedTag(ResolveEquipmentSlot(AttackTag));
	const UAbilitySystemComponent* AbilitySystem = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	return RequiredEquippedTag.IsValid() && AbilitySystem && AbilitySystem->HasMatchingGameplayTag(RequiredEquippedTag)
		&& Movement && Movement->IsMovingOnGround();
}

void UTerGameplayAbility_Attack::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	AActor* Avatar = ActorInfo->AvatarActor.Get();
#if !UE_BUILD_SHIPPING
	UTerPlayerDebugComponent* Debug = Avatar ? Avatar->FindComponentByClass<UTerPlayerDebugComponent>() : nullptr;
#endif
	UTerComboComponent* Combo = Avatar ? Avatar->FindComponentByClass<UTerComboComponent>() : nullptr;
	const ATerPlayerState* PlayerState = Cast<ATerPlayerState>(ActorInfo->OwnerActor.Get());
	const FTerPlayerSpec* PlayerSpec = PlayerState ? &PlayerState->GetPlayerSpec() : nullptr;
	const FGameplayTag AttackTag = Combo ? Combo->ResolveAttack(AttackInput) : FGameplayTag();
	const ETerEquipmentSlot EquipmentSlot = ResolveEquipmentSlot(AttackTag);
	const UTerAttackMotionData* AttackData = PlayerSpec ? PlayerSpec->GetAttackData(AttackTag) : nullptr;
	if (!Combo || !AttackData || !AttackData->Montage || EquipmentSlot == ETerEquipmentSlot::None ||
		!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
#if !UE_BUILD_SHIPPING
		if (Debug)
		{
			const TCHAR* Reason = !Combo ? TEXT("combo component missing") :
				!PlayerSpec ? TEXT("player spec missing") : !AttackData ? TEXT("attack data missing") :
				!AttackData->Montage ? TEXT("montage missing") : EquipmentSlot == ETerEquipmentSlot::None ?
				TEXT("equipment slot unresolved") : TEXT("ability commit failed");
			Debug->RecordEvent(FString::Printf(TEXT("Attack failed: %s"), Reason));
		}
#endif
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ActiveCombo = Combo;
	ActiveEquipmentSlot = EquipmentSlot;
	Combo->SetLastAttackEquipmentSlot(EquipmentSlot);
	ActiveAttackTag = AttackTag;
	ActiveDamageMultiplier = FMath::IsFinite(AttackData->DamageMultiplier)
		? FMath::Max(0.0f, AttackData->DamageMultiplier) : 0.0f;
	const UAbilitySystemComponent* AbilitySystem = ActorInfo->AbilitySystemComponent.Get();
	const float ImpactPower = AbilitySystem ? AbilitySystem->GetNumericAttribute(
		UTerPlayerAttributeSet::GetImpactPowerAttribute()) : 0.0f;
	ActivePoiseDamage = FMath::IsFinite(ImpactPower) && FMath::IsFinite(AttackData->PoiseDamage)
		? FMath::Max(0.0f, ImpactPower) * FMath::Max(0.0f, AttackData->PoiseDamage) : 0.0f;
	ResolveArmorDamage(AttackTag);
	if (UTerAttackTraceComponent* Trace = Avatar->FindComponentByClass<UTerAttackTraceComponent>())
	{
		ActiveTrace = Trace;
		Trace->OnTraceHit.AddUniqueDynamic(this, &ThisClass::HandleAttackTraceHit);
	}
#if !UE_BUILD_SHIPPING
	if (UTerAttackTraceComponent* Trace = Avatar->FindComponentByClass<UTerAttackTraceComponent>())
	{
		Trace->ResetDebugHitCounts();
	}
#endif
	Combo->OnTransitionReady.AddUObject(this, &ThisClass::OnTransitionReady);
	Combo->OnCanMove.AddUObject(this, &ThisClass::OnCanMove);
	Combo->OnMovementRequested.AddUObject(this, &ThisClass::OnMontageCancelled);
	Combo->BeginAttack(AttackInput);
	if (!IsActive() || ActiveCombo.Get() != Combo)
	{
#if !UE_BUILD_SHIPPING
		if (Debug)
		{
			Debug->RecordEvent(TEXT("Attack failed: ended during setup"));
		}
#endif
		return;
	}
#if !UE_BUILD_SHIPPING
	if (Debug)
	{
		Debug->RecordEvent(FString::Printf(TEXT("Attack started: %s"), *AttackTag.ToString()));
	}
#endif
	if (!SetWeaponPresentationState(Avatar, EquipmentSlot, ETerWeaponPresentationState::Action, AttackData))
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
#if !UE_BUILD_SHIPPING
		if (Debug)
		{
			Debug->RecordEvent(TEXT("Attack failed: ended while starting montage"));
		}
#endif
		return;
	}
	UAnimInstance* AnimInstance = ActorInfo->GetAnimInstance();
	FAnimMontageInstance* MontageInstance = AnimInstance ? AnimInstance->GetActiveInstanceForMontage(AttackData->Montage) : nullptr;
	if (!MontageInstance)
	{
#if !UE_BUILD_SHIPPING
		if (Debug)
		{
			Debug->RecordEvent(TEXT("Attack failed: montage did not start"));
		}
#endif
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
	if (UTerAttackTraceComponent* Trace = ActiveTrace.Get())
	{
		Trace->OnTraceHit.RemoveDynamic(this, &ThisClass::HandleAttackTraceHit);
	}
	ActiveTrace.Reset();
	ActiveAttackTag = FGameplayTag();
	ActiveDamageMultiplier = 0.0f;
	ActivePoiseDamage = 0.0f;
	ActiveWeakArmorDamage = 0;
	ActiveStrongArmorDamage = 0;
	ActiveSpecialArmorDamage = 0;
	UTerComboComponent* Combo = ActiveCombo.Get();
	ActiveCombo.Reset();
#if !UE_BUILD_SHIPPING
	AActor* DebugAvatar = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	UTerPlayerDebugComponent* Debug = DebugAvatar ? DebugAvatar->FindComponentByClass<UTerPlayerDebugComponent>() : nullptr;
	if (Debug && Combo)
	{
		Debug->RecordEvent(bWasCancelled ? TEXT("Attack cancelled") : TEXT("Attack completed"));
	}
#endif
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(MontageEndTimer);
	}
	if (Combo)
	{
		if (ATerCharacter* Character = Cast<ATerCharacter>(Combo->GetOwner()))
		{
			Character->GetTerCharacterMovement()->EndAttackRotation();
			Character->GetTerCharacterMovement()->EndAttackRotationWindow();
		}
		Combo->OnTransitionReady.RemoveAll(this);
		Combo->OnCanMove.RemoveAll(this);
		Combo->OnMovementRequested.RemoveAll(this);
		if (UTerAttackTraceComponent* Trace = Combo->GetOwner()->FindComponentByClass<UTerAttackTraceComponent>())
		{
			Trace->EndTrace();
		}
		if (UTerAttackAreaComponent* Area = Combo->GetOwner()->FindComponentByClass<UTerAttackAreaComponent>())
		{
			Area->EndArea();
		}
	}
	UAbilitySystemComponent* AbilitySystem = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
	const FGameplayAbilitySpecHandle NextAbility = Combo ? Combo->FinishAttack(bWasCancelled) : FGameplayAbilitySpecHandle();
	const bool bHandoffSucceeded = Combo && AbilitySystem && NextAbility.IsValid() &&
		AbilitySystem->TryActivateAbility(NextAbility) && Combo->IsAttacking();
	if (Combo && NextAbility.IsValid() && !bHandoffSucceeded)
	{
#if !UE_BUILD_SHIPPING
		if (Debug)
		{
			Debug->RecordEvent(TEXT("Combo handoff failed"));
		}
#endif
		Combo->ResetCombo();
	}
	if (!bHandoffSucceeded)
	{
		AActor* Avatar = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
		SetWeaponPresentationState(Avatar, EquipmentSlot, ETerWeaponPresentationState::Stowed);
	}
}

void UTerGameplayAbility_Attack::ResolveArmorDamage(const FGameplayTag& AttackTag)
{
	ActiveWeakArmorDamage = 0;
	ActiveStrongArmorDamage = 0;
	ActiveSpecialArmorDamage = 0;

	const int32 ComboDamage = AttackTag == TerItemTags::Equipment_Katana_Attack1
		|| AttackTag == TerItemTags::Equipment_GreatSword_Attack1 ? 1
		: AttackTag == TerItemTags::Equipment_Katana_Attack2
			|| AttackTag == TerItemTags::Equipment_GreatSword_Attack2 ? 2 : 3;
	if (AttackTag.MatchesTag(TerItemTags::Equipment_Katana))
	{
		ActiveWeakArmorDamage = ComboDamage;
	}
	else if (AttackTag.MatchesTag(TerItemTags::Equipment_GreatSword))
	{
		ActiveStrongArmorDamage = ComboDamage;
	}

	if (ComboDamage == 3)
	{
		ActiveSpecialArmorDamage = 1;
	}
}

void UTerGameplayAbility_Attack::HandleAttackTraceHit(const FHitResult& HitResult)
{
	if (!IsActive() || !HitResult.GetActor())
	{
		return;
	}

	AActor* Avatar = GetAvatarActorFromActorInfo();
	FTerCombatHitDispatchParams Params;
	Params.SourceAbilitySystem = GetAbilitySystemComponentFromActorInfo();
	Params.Target = HitResult.GetActor();
	Params.HitResult = HitResult;
	Params.HitId = ActiveAttackTag.GetTagName();
	Params.AttackDirection = Avatar ? HitResult.GetActor()->GetActorLocation() - Avatar->GetActorLocation() : FVector::ZeroVector;
	Params.bCanBeGuarded = true;
	Params.AttackPowerMultiplier = ActiveDamageMultiplier;
	Params.PoiseDamage = ActivePoiseDamage;
	Params.WeakArmorDamage = ActiveWeakArmorDamage;
	Params.StrongArmorDamage = ActiveStrongArmorDamage;
	Params.SpecialArmorDamage = ActiveSpecialArmorDamage;
	FTerCombatHitDispatcher::Dispatch(Params);
}

void UTerGameplayAbility_Attack::OnTransitionReady()
{
#if !UE_BUILD_SHIPPING
	AActor* Avatar = GetAvatarActorFromActorInfo();
	if (UTerPlayerDebugComponent* Debug = Avatar ? Avatar->FindComponentByClass<UTerPlayerDebugComponent>() : nullptr)
	{
		Debug->RecordEvent(TEXT("Combo transition requested"));
	}
#endif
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
