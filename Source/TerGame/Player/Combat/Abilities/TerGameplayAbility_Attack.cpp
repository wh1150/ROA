#include "TerGameplayAbility_Attack.h"

#include "TerAbilityTask_AttackSpeed.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Abilities/Tasks/AbilityTask_ApplyRootMotionConstantForce.h"
#include "Abilities/Tasks/AbilityTask_WaitInputRelease.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Camera/ScreenEffect/TerScreenEffect.h"
#include "Camera/TerCameraTags.h"
#include "Character/TerCharacter.h"
#include "Combat/Component/TerAttackSoundComponent.h"
#include "Combat/Component/TerDamageReceiverComponent.h"
#include "Combat/Component/TerPlayerCombatComponent.h"
#include "Combat/Damage/TerCombatHitDispatcher.h"
#include "Combat/Data/TerCombatReactionTypes.h"
#include "Combat/GAS/TerGameplayEffectContext.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Components/AudioComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "GameFramework/RootMotionSource.h"
#include "Player/Combat/PlayerAttack/TerPlayerAttackComponent.h"
#include "Player/Combat/AttackArea/TerAttackAreaComponent.h"
#include "Player/Combat/Combo/TerComboComponent.h"
#include "Player/Combat/Combo/TerChargeComboComponent.h"
#include "Player/Combat/Combo/Notify/State/TerAnimNotifyState_PlayerAttackAimGuide.h"
#include "Player/Combat/Combo/Notify/State/TerAnimNotifyState_PlayerAttackMovement.h"
#include "Player/Combat/Combo/Notify/State/TerAnimNotifyState_PlayerAttackSpeed.h"
#include "Player/Combat/Data/TerAttackMotionData.h"
#include "Player/Combat/Data/TerBurstSlotUpgradeModuleData.h"
#include "Player/Combat/Data/TerAttackChargeData.h"
#include "Player/Combat/Data/TerAttackFollowUpData.h"
#include "Player/Combat/Data/TerChargeMotionData.h"
#include "Player/Combat/Data/TerAttackMotionPreset.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#include "Player/Data/TerCharacterMovementProfile.h"
#if !UE_BUILD_SHIPPING
#include "Player/Component/TerPlayerDebugComponent.h"
#endif
#include "Player/Component/TerWeaponPresentationComponent.h"
#include "Player/Component/TerEquipmentManagerComponent.h"
#include "Player/Data/TerCharacterSoundData.h"
#include "Player/TerPlayerState.h"
#include "Player/TerPlayerAttackMessage.h"
#include "Player/TerPlayerUIMessages.h"
#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "Player/TerPlayerTags.h"
#include "Player/Event/TerPlayerEventLibrary.h"
#include "Player/Event/TerPlayerBurstEvents.h"
#include "Player/Event/TerPlayerEventTags.h"
#include "Items/TerItemInstance.h"
#include "Sound/SoundBase.h"
#include "Sound/TerSoundSubsystem.h"
#include "Sound/TerSoundTags.h"
#include "TimerManager.h"
#include "Items/TerItemTags.h"
#include "Skill/TerSkillTags.h"
#include "TerLogChannels.h"
#include "Perception/AISense_Hearing.h"
#include "TransformMotion/TerPresentationActor.h"
#include "TransformMotion/TerChargedSheathComponent.h"
#include "World/Breakable/TerBreakableActor.h"

namespace TerGameplayAbilityAttackPrivate
{
	const FName JumpStartSection(TEXT("Start"));
	const FName JumpLoopSection(TEXT("Loop"));
	const FName JumpEndSection(TEXT("End"));

	bool IsStrongAttackUnlocked(const FGameplayTag AttackTag, const UAbilitySystemComponent* AbilitySystem)
	{
		return AttackTag != TerItemTags::Equipment_GreatSword_Attack1 ||
			(AbilitySystem && AbilitySystem->HasMatchingGameplayTag(TerSkillTags::StrongAttack_Unlock));
	}

	bool IsBurstUnlocked(const FGameplayTag AttackTag, const UAbilitySystemComponent* AbilitySystem)
	{
		const int32 BurstNumber = TerPlayerBurstEvents::GetNumber(AttackTag);
		if (BurstNumber == 0) return true;
		const FGameplayTag UnlockTags[] = {TerSkillTags::Burst_Unlock1, TerSkillTags::Burst_Unlock2,
			TerSkillTags::Burst_Unlock3, TerSkillTags::Burst_Unlock4};
		return AbilitySystem && AbilitySystem->HasMatchingGameplayTag(UnlockTags[BurstNumber - 1]);
	}

	// 버스트 추가타(FollowUp 목록의 다음 공격)는 해당 버스트 번호의 추가타 스킬을 배워야 이어진다.
	bool IsBurstFollowUpUnlocked(const FGameplayTag AttackTag, const UAbilitySystemComponent* AbilitySystem)
	{
		const int32 BurstNumber = TerPlayerBurstEvents::GetNumber(AttackTag);
		if (BurstNumber == 0) return false;
		const FGameplayTag FollowUpTags[] = {TerSkillTags::Burst_FollowUp1, TerSkillTags::Burst_FollowUp2,
			TerSkillTags::Burst_FollowUp3, TerSkillTags::Burst_FollowUp4};
		return AbilitySystem && AbilitySystem->HasMatchingGameplayTag(FollowUpTags[BurstNumber - 1]);
	}

	bool IsJumpAttack(const FGameplayTag AttackTag)
	{
		return AttackTag == TerItemTags::Equipment_Katana_JumpAttack || AttackTag == TerItemTags::Equipment_Katana_JumpAttack2 ||
			AttackTag == TerItemTags::Equipment_GreatSword_JumpStrongAttack;
	}

	FTerEquipmentSlot ResolveEquipmentSlot(const FGameplayTag AttackTag, const UTerAttackMotionData* AttackData)
	{
		const FGameplayTag WeaponTag = AttackData && AttackData->AttackType == ETerAttackType::Burst
			? AttackData->AttackTag : AttackTag;
		if (WeaponTag.MatchesTag(TerItemTags::Equipment_Katana))
		{
			return TerEquipmentSlots::Katana;
		}
		if (WeaponTag.MatchesTag(TerItemTags::Equipment_GreatSword))
		{
			return TerEquipmentSlots::GreatSword;
		}
		return FTerEquipmentSlot();
	}

	FGameplayTag GetRequiredEquippedTag(const FTerEquipmentSlot EquipmentSlot)
	{
		if (EquipmentSlot == TerEquipmentSlots::Katana)
		{
			return TerItemTags::Equipment_Equipped_Katana;
		}
		if (EquipmentSlot == TerEquipmentSlots::GreatSword)
		{
			return TerItemTags::Equipment_Equipped_GreatSword;
		}
		return FGameplayTag();
	}

	bool SetWeaponPresentationState(
		AActor* Avatar,
		const FTerEquipmentSlot EquipmentSlot,
		const ETerWeaponPresentationState PresentationState,
		const UTerAttackMotionData* AttackMotion = nullptr,
		const FName ActionSocketOverride = NAME_None)
	{
		if (!EquipmentSlot.IsValid())
		{
			return false;
		}

		UTerWeaponPresentationComponent* Presentation = Avatar
			? Avatar->FindComponentByClass<UTerWeaponPresentationComponent>()
			: nullptr;
		return Presentation && Presentation->SetWeaponPresentationState(EquipmentSlot, PresentationState, AttackMotion, ActionSocketOverride);
	}

	void RefreshBurstState(
		const AActor* OwnerActor,
		const UAbilitySystemComponent* AbilitySystem,
		const FGameplayTag& AttackTag,
		const UTerAttackMotionData* AttackData,
		TArray<TObjectPtr<UTerBurstSlotUpgradeModuleData>>& OutModules,
		FTerBurstModifiers& OutModifiers)
	{
		OutModules.Reset();
		OutModifiers = FTerBurstModifiers();
		if (!AttackData || AttackData->AttackType != ETerAttackType::Burst)
		{
			return;
		}
		const ATerPlayerState* PlayerState = Cast<ATerPlayerState>(OwnerActor);
		if (const UTerEquipmentManagerComponent* Equipment = PlayerState ? PlayerState->GetEquipmentManagerComponent() : nullptr)
		{
			TArray<UTerBurstSlotUpgradeModuleData*> Modules;
			Equipment->GetBurstSlotUpgradeModules(Modules);
			for (UTerBurstSlotUpgradeModuleData* Module : Modules)
			{
				OutModules.Add(Module);
			}
		}
		OutModifiers = TerBurstModifiers::Query(OwnerActor, TerPlayerBurstEvents::GetNumber(AttackTag));
		// 버스트 데미지 증가 스킬(%)은 버스트 모듈 배율에 곱한다.
		if (AbilitySystem && AbilitySystem->HasAttributeSetForAttribute(UTerPlayerAttributeSet::GetBurstDamageBonusPercentAttribute()))
		{
			OutModifiers.DamageMultiplier *= 1.0f
				+ AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetBurstDamageBonusPercentAttribute()) / 100.0f;
		}
	}
}

UTerGameplayAbility_Attack::UTerGameplayAbility_Attack()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalOnly;
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Dash);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Rest);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Reacting);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Dead);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_GuardStun);
	CancelAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_Guard);
	CancelAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_UseItem);
	CancelAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_Interact);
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
	const UTerPlayerAbilitySystemComponent* PlayerAbilitySystem = Character ? Character->GetTerAbilitySystemComponent() : nullptr;
	if (PlayerAbilitySystem && PlayerAbilitySystem->IsGuardAttackBlocked())
	{
		return false;
	}
	const UTerCharacterMovementComponent* Movement = Character ? Character->GetTerCharacterMovement() : nullptr;
	if (Character && Character->bPressedJump &&
		Movement && Movement->IsMovingOnGround())
	{
		return false;
	}
	const UTerComboComponent* Combo = UTerComboComponent::FindActiveCombo(Avatar);
	const UTerChargeComboComponent* ChargeCombo = Cast<UTerChargeComboComponent>(Combo);
	if (!Combo || Combo->IsAttacking() || (ChargeCombo && ChargeCombo->IsChargeActive()))
	{
		return false;
	}
	const FGameplayTag AttackTag = Combo->ResolveAttack(AttackInput);
	const ATerPlayerState* PlayerState = Cast<ATerPlayerState>(ActorInfo ? ActorInfo->OwnerActor.Get() : nullptr);
	const UTerAttackMotionData* AttackData = PlayerState ? PlayerState->GetAttackData(AttackTag) : nullptr;
	const bool bJumpAttack = TerGameplayAbilityAttackPrivate::IsJumpAttack(AttackTag);
	const bool bStrongJumpAttack = AttackTag == TerItemTags::Equipment_GreatSword_JumpStrongAttack;
	if (bJumpAttack && (!AttackData || !AttackData->Montage ||
		(!bStrongJumpAttack && AttackData->AttackType != ETerAttackType::Weak)))
	{
		return false;
	}
	if (bStrongJumpAttack &&
		(!AttackData->Montage->IsValidSectionName(TerGameplayAbilityAttackPrivate::JumpStartSection) ||
		!AttackData->Montage->IsValidSectionName(TerGameplayAbilityAttackPrivate::JumpLoopSection) ||
		!AttackData->Montage->IsValidSectionName(TerGameplayAbilityAttackPrivate::JumpEndSection)))
	{
		return false;
	}
	if (AttackData && AttackData->AttackType == ETerAttackType::Burst &&
		AttackData->BurstType == ETerBurstType::FollowUp &&
		(!AttackData->FollowUpData || AttackData->FollowUpData->FollowUpList.IsEmpty()))
	{
		return false;
	}
	if (AttackData && AttackInput == ETerAttackInput::Strong &&
		AttackTag == TerItemTags::Equipment_GreatSword_Attack1 && AttackData->BurstType == ETerBurstType::Charge &&
		(!ChargeCombo || !AttackData->Montage || !AttackData->ChargeData ||
			!AttackData->ChargeData->ChargeMotion || !AttackData->ChargeData->ChargeMotion->StartMotion ||
			!AttackData->ChargeData->ChargeMotion->LoopMotion || !AttackData->ChargeData->ChargeAttack ||
			!AttackData->ChargeData->ChargeAttack->Montage))
	{
		return false;
	}
	const UTerEquipmentManagerComponent* Equipment = PlayerState ? PlayerState->GetEquipmentManagerComponent() : nullptr;
	const FGameplayTag RequiredEquippedTag = Equipment ? Equipment->GetEquippedTagForSlot(
		TerGameplayAbilityAttackPrivate::ResolveEquipmentSlot(AttackTag, AttackData)) : FGameplayTag();
	const UAbilitySystemComponent* AbilitySystem = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	return AttackData && RequiredEquippedTag.IsValid() && AbilitySystem && AbilitySystem->HasMatchingGameplayTag(RequiredEquippedTag)
		&& TerGameplayAbilityAttackPrivate::IsBurstUnlocked(AttackTag, AbilitySystem)
		&& TerGameplayAbilityAttackPrivate::IsStrongAttackUnlocked(AttackTag, AbilitySystem)
		&& Movement && (bJumpAttack ? Movement->CanStartJumpAttack() : Movement->IsMovingOnGround());
}

void UTerGameplayAbility_Attack::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	bJumpAttackLanded = false;
	bStrongJumpAttackEndStarted = false;
	bBurstExecutionStarted = false;
	bBurstEndEventSent = false;
	bHasReachedBurstCanMove = false;
	bAttackEndEventPending = false;
	ActiveBurstModifiers = FTerBurstModifiers();
	LastFollowUpEventStage = 0;
	AActor* Avatar = ActorInfo->AvatarActor.Get();
#if !UE_BUILD_SHIPPING
	UTerPlayerDebugComponent* Debug = Avatar ? Avatar->FindComponentByClass<UTerPlayerDebugComponent>() : nullptr;
#endif
	UTerComboComponent* Combo = UTerComboComponent::FindActiveCombo(Avatar);
	UTerChargeComboComponent* ChargeCombo = Cast<UTerChargeComboComponent>(Combo);
	const ATerPlayerState* PlayerState = Cast<ATerPlayerState>(ActorInfo->OwnerActor.Get());
	const FTerPlayerSpec* PlayerSpec = PlayerState ? &PlayerState->GetPlayerSpec() : nullptr;
	const FGameplayTag AttackTag = Combo ? Combo->ResolveAttack(AttackInput) : FGameplayTag();
	const UTerAttackMotionData* AttackData = PlayerSpec ? PlayerSpec->GetAttackData(AttackTag) : nullptr;
	const FTerEquipmentSlot EquipmentSlot = TerGameplayAbilityAttackPrivate::ResolveEquipmentSlot(AttackTag, AttackData);
	if (!Combo || !AttackData || !AttackData->Montage || !EquipmentSlot.IsValid() ||
		!TerGameplayAbilityAttackPrivate::IsBurstUnlocked(AttackTag, ActorInfo->AbilitySystemComponent.Get()) ||
		!TerGameplayAbilityAttackPrivate::IsStrongAttackUnlocked(AttackTag, ActorInfo->AbilitySystemComponent.Get()) ||
		!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
#if !UE_BUILD_SHIPPING
		if (Debug)
		{
			const TCHAR* Reason = !Combo ? TEXT("combo component missing") :
				!PlayerSpec ? TEXT("player spec missing") : !AttackData ? TEXT("attack data missing") :
				!AttackData->Montage ? TEXT("montage missing") : !EquipmentSlot.IsValid() ?
				TEXT("equipment slot unresolved") :
				!TerGameplayAbilityAttackPrivate::IsBurstUnlocked(AttackTag, ActorInfo->AbilitySystemComponent.Get()) ?
				TEXT("burst locked") :
				!TerGameplayAbilityAttackPrivate::IsStrongAttackUnlocked(AttackTag, ActorInfo->AbilitySystemComponent.Get()) ?
				TEXT("strong attack locked") : TEXT("ability commit failed");
			Debug->RecordEvent(FString::Printf(TEXT("Attack failed: %s"), Reason));
		}
#endif
		if (ChargeCombo)
		{
			ChargeCombo->ResetCombo();
		}
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ActiveCombo = Combo;
	if (UTerPlayerCombatComponent* Combat = Avatar->FindComponentByClass<UTerPlayerCombatComponent>())
	{
		Combat->StopHitRecoveryMontage();
	}
	if (ATerCharacter* Character = Cast<ATerCharacter>(Avatar))
	{
		Character->GetTerCharacterMovement()->StopJumpAttackLandingSlide();
	}
	FollowUpState.Attacks.Reset();
	FollowUpState.NextIndex = 0;
	bBurstUseEventSent = false;
	
	if (AttackData->AttackType == ETerAttackType::Burst && AttackData->BurstType == ETerBurstType::FollowUp && AttackData->FollowUpData)
	{
		FollowUpState.Attacks = AttackData->FollowUpData->FollowUpList;
	}
	SetActiveAttack(AttackTag, AttackData);
	TerGameplayAbilityAttackPrivate::RefreshBurstState(
		ActorInfo->OwnerActor.Get(),
		ActorInfo->AbilitySystemComponent.Get(),
		AttackTag,
		AttackData,
		ActiveBurstSlotUpgradeModules,
		ActiveBurstModifiers);
	AttackContext.EquipmentSlot = EquipmentSlot;
	if (UTerPlayerAttackComponent* Trace = Avatar->FindComponentByClass<UTerPlayerAttackComponent>())
	{
		ActiveTrace = Trace;
		Trace->OnTraceHit.AddUniqueDynamic(this, &ThisClass::HandleAttackTraceHit);
		Trace->OnArmorTraceHit.AddUniqueDynamic(this, &ThisClass::HandleArmorTraceHit);
		Trace->OnTraceStarted.AddUObject(this, &ThisClass::HandleAttackTraceStarted);
		Trace->OnTraceEnded.AddUObject(this, &ThisClass::ResetAttackTraceHits);
	}
#if !UE_BUILD_SHIPPING
	if (UTerPlayerAttackComponent* Trace = Avatar->FindComponentByClass<UTerPlayerAttackComponent>())
	{
		Trace->ResetDebugHitCounts();
	}
#endif
	Combo->OnTransitionReady.AddUObject(this, &ThisClass::OnTransitionReady);
	Combo->OnCanMove.AddUObject(this, &ThisClass::OnCanMove);
	Combo->OnMovementRequested.AddUObject(this, &ThisClass::OnMontageCancelled);
	if (ChargeCombo && AttackInput == ETerAttackInput::Strong &&
		AttackTag == TerItemTags::Equipment_GreatSword_Attack1 && AttackData->BurstType == ETerBurstType::Charge)
	{
		if (!ChargeCombo->BeginChargeInput())
		{
			OnMontageCancelled();
			return;
		}
		if (!IsActive() || ActiveCombo.Get() != Combo)
		{
			return;
		}
		if (ATerCharacter* Character = Cast<ATerCharacter>(Avatar))
		{
			Character->ConsumeMovementInputVector();
			Character->GetTerCharacterMovement()->StopMovementImmediately();
		}
		if (UTerPlayerCombatComponent* Combat = Avatar->FindComponentByClass<UTerPlayerCombatComponent>())
		{
			ChargeState.Combat = Combat;
			Combat->SetRootMotionSuppressed(ETerPlayerRootMotionSuppression::Charge, true);
		}
		OnChargeInputAccepted();
		if (!IsActive() || !ChargeCombo->IsChargeActive())
		{
			return;
		}
		UAbilityTask_WaitInputRelease* ReleaseTask = UAbilityTask_WaitInputRelease::WaitInputRelease(this, true);
		ReleaseTask->OnRelease.AddDynamic(this, &ThisClass::OnChargeReleased);
		ReleaseTask->ReadyForActivation();
		return;
	}
	Combo->BeginAttack(AttackInput, TerGameplayAbilityAttackPrivate::IsJumpAttack(AttackTag));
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
	PlayAttackMontage();
}

void UTerGameplayAbility_Attack::PlayAttackMontage()
{
	UTerComboComponent* Combo = ActiveCombo.Get();
	const UTerAttackMotionData* AttackData = AttackContext.AttackData.Get();
	AActor* Avatar = GetAvatarActorFromActorInfo();
	const FGameplayTag AttackTag = AttackContext.AttackTag;
	const FTerEquipmentSlot EquipmentSlot = AttackContext.EquipmentSlot;
	if (!IsActive() || !Combo || !AttackData || !AttackData->Montage)
	{
		OnMontageCancelled();
		return;
	}
	ApplyPoiseMultiplier(AttackData->PoiseMultiplier);
#if !UE_BUILD_SHIPPING
	UTerPlayerDebugComponent* Debug = Avatar ? Avatar->FindComponentByClass<UTerPlayerDebugComponent>() : nullptr;
	if (Debug)
	{
		Debug->RecordEvent(FString::Printf(TEXT("Attack started: %s"), *AttackTag.ToString()));
	}
#endif
	if (!TerGameplayAbilityAttackPrivate::SetWeaponPresentationState(
		Avatar, EquipmentSlot, ETerWeaponPresentationState::Action, AttackData))
	{
		UE_LOG(LogTer, Verbose, TEXT("Could not set weapon presentation to Action for '%s'."), *AttackTag.ToString());
	}
	if (ATerCharacter* Character = Cast<ATerCharacter>(Avatar))
	{
		const UTerAnimNotifyState_PlayerAttackAimGuide* AimGuide =
			UTerAnimNotifyState_PlayerAttackAimGuide::FindInMontage(AttackData->Montage);
		Character->GetTerCharacterMovement()->BeginAttackRotation(
			AimGuide ? AimGuide->TargetSearchDistance : 0.0f, AimGuide ? AimGuide->TargetSearchSideAngle : 0.0f);
	}
	const ATerPlayerState* PlayerState = Cast<ATerPlayerState>(CurrentActorInfo->OwnerActor.Get());
	const UTerAttackMotionPreset* Preset = PlayerState ? PlayerState->GetCurrentAttackPreset() : nullptr;
	const float PlayRate = Preset ? Preset->GetAttackPlayRate(AttackTag) : 1.0f;
	const bool bJumpAttack = TerGameplayAbilityAttackPrivate::IsJumpAttack(AttackTag);
	const bool bStrongJumpAttack = AttackTag == TerItemTags::Equipment_GreatSword_JumpStrongAttack;
	if (bJumpAttack)
	{
		ATerCharacter* Character = Cast<ATerCharacter>(Avatar);
		UAnimInstance* AnimInstance = CurrentActorInfo->GetAnimInstance();
		if (!Character || !AnimInstance || !Character->GetTerCharacterMovement()->CanStartJumpAttack())
		{
			OnMontageCancelled();
			return;
		}
		if (UTerPlayerCombatComponent* Combat = Character->GetPlayerCombatComponent())
		{
			JumpAttackCombat = Combat;
			Combat->SetRootMotionSuppressed(ETerPlayerRootMotionSuppression::JumpAttack, true);
		}
		Character->LandedDelegate.AddUniqueDynamic(this, &ThisClass::OnJumpAttackLanded);
		if (bStrongJumpAttack)
		{
			Character->GetTerCharacterMovement()->BeginJumpAttack(AttackData->Montage);
		}
	}
	UAbilityTask_PlayMontageAndWait* Task = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this, NAME_None, AttackData->Montage, PlayRate,
		bStrongJumpAttack ? TerGameplayAbilityAttackPrivate::JumpStartSection : NAME_None, true, 1.0f, 0.0f, true);
	AttackMontageTask = Task;
	Task->OnCompleted.AddDynamic(this, &ThisClass::OnMontageCompleted);
	Task->OnInterrupted.AddDynamic(this, &ThisClass::OnMontageCancelled);
	Task->OnCancelled.AddDynamic(this, &ThisClass::OnMontageCancelled);
	Task->ReadyForActivation();
	if (!IsActive() || ActiveCombo.Get() != Combo || AttackMontageTask != Task)
	{
#if !UE_BUILD_SHIPPING
		if (Debug)
		{
			Debug->RecordEvent(TEXT("Attack failed: ended while starting montage"));
		}
#endif
		return;
	}
	UAnimInstance* AnimInstance = CurrentActorInfo->GetAnimInstance();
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
	if (bStrongJumpAttack)
	{
		MontageInstance->SetNextSectionName(TerGameplayAbilityAttackPrivate::JumpStartSection, TerGameplayAbilityAttackPrivate::JumpLoopSection);
		MontageInstance->SetNextSectionName(TerGameplayAbilityAttackPrivate::JumpLoopSection, TerGameplayAbilityAttackPrivate::JumpLoopSection);
		MontageInstance->SetNextSectionName(TerGameplayAbilityAttackPrivate::JumpEndSection, NAME_None);
	}
	GetWorld()->GetTimerManager().SetTimer(MontageEndTimer, this, &ThisClass::CheckMontageEnd, 0.02f, true);
	const UTerChargeComboComponent* ChargeCombo = Cast<UTerChargeComboComponent>(Combo);
	EndBurstCharge(ChargeCombo && ChargeCombo->IsCurrentAttackCharged());
	if (!IsActive() || ActiveCombo.Get() != Combo)
	{
		return;
	}
	NotifyAttackStarted();
	
	// 적 청각 처리에 사용: 맞든 안 맞든 공격 시작 순간 주변 Walker 가 알아차린다.
	if (Avatar)
	{
		static const FName AttackNoiseTag(TEXT("PlayerAttack"));
		UAISense_Hearing::ReportNoiseEvent(Avatar, Avatar->GetActorLocation(), 1.f, Avatar, 0.f, AttackNoiseTag);
	}
	
	if (UGameplayMessageSubsystem::HasInstance(this))
	{
		FTerPlayerAttackStartedMessage Message;
		Message.Character = Avatar;
		Message.AttackTag = AttackTag;
		Message.AttackType = AttackData->AttackType;
		UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerPlayerTags::Message_Player_AttackStarted, Message);
	}
}

void UTerGameplayAbility_Attack::PlayFollowUpAttack(const UTerAttackMotionData* AttackData)
{
	UTerComboComponent* Combo = ActiveCombo.Get();
	UAbilitySystemComponent* AbilitySystem = GetAbilitySystemComponentFromActorInfo();
	const FTerEquipmentSlot EquipmentSlot = TerGameplayAbilityAttackPrivate::ResolveEquipmentSlot(AttackContext.AttackTag, AttackData);
	const FGameplayTag RequiredEquippedTag = TerGameplayAbilityAttackPrivate::GetRequiredEquippedTag(EquipmentSlot);
	if (!Combo || !AttackData || AttackData->AttackType != ETerAttackType::Burst || !AttackData->Montage ||
		!TerGameplayAbilityAttackPrivate::IsBurstUnlocked(AttackContext.AttackTag, AbilitySystem) ||
		!RequiredEquippedTag.IsValid() || !AbilitySystem || !AbilitySystem->HasMatchingGameplayTag(RequiredEquippedTag))
	{
		OnMontageCancelled();
		return;
	}

	GetWorld()->GetTimerManager().ClearTimer(MontageEndTimer);
	ResetAttackSpeed();
	EndAttackMovement(MovementState.Window.Get());
	if (UTerPlayerAttackComponent* Trace = ActiveTrace.Get())
	{
		Trace->EndTrace();
	}
	if (UTerAttackAreaComponent* Area = Combo->GetOwner()->FindComponentByClass<UTerAttackAreaComponent>())
	{
		Area->EndArea();
	}
	if (ATerCharacter* Character = Cast<ATerCharacter>(Combo->GetOwner()))
	{
		Character->GetTerCharacterMovement()->EndAttackRotation();
		Character->GetTerCharacterMovement()->EndAttackRotationWindow();
		Character->GetTerCharacterMovement()->EndAttackAimGuide();
	}
	// Stop the previous task without treating the montage handoff as an ability cancellation.
	if (AttackMontageTask)
	{
		AttackMontageTask->OnCompleted.Clear();
		AttackMontageTask->OnInterrupted.Clear();
		AttackMontageTask->OnCancelled.Clear();
		AttackMontageTask->EndTask();
		AttackMontageTask = nullptr;
	}
	if (UAnimInstance* AnimInstance = CurrentActorInfo->GetAnimInstance())
	{
		if (FAnimMontageInstance* Instance = AnimInstance->GetActiveInstanceForMontage(GetCurrentMontage()))
		{
			Instance->OnMontageBlendedInEnded.Unbind();
			Instance->OnMontageBlendingOutStarted.Unbind();
			Instance->OnMontageEnded.Unbind();
		}
	}
	if (AbilitySystem->GetAnimatingAbility() == this)
	{
		AbilitySystem->CurrentMontageStop();
	}
	if (!IsActive() || ActiveCombo.Get() != Combo)
	{
		return;
	}

	SetActiveAttack(AttackContext.AttackTag, AttackData);
	AttackContext.EquipmentSlot = EquipmentSlot;
	Combo->BeginAttack(ETerAttackInput::Strong);
	if (IsActive() && ActiveCombo.Get() == Combo)
	{
		PlayAttackMontage();
	}
}

void UTerGameplayAbility_Attack::ApplyPoiseMultiplier(const float Multiplier)
{
	ClearPoiseMultiplier();
	AActor* Avatar = GetAvatarActorFromActorInfo();
	if (UTerPoiseComponent* Poise = Avatar ? Avatar->FindComponentByClass<UTerPoiseComponent>() : nullptr)
	{
		ActivePoise = Poise;
		PoiseHandle = Poise->AddAttackHyperArmor(Multiplier);
	}
}

void UTerGameplayAbility_Attack::ClearPoiseMultiplier()
{
	if (UTerPoiseComponent* Poise = ActivePoise.Get())
	{
		Poise->RemoveAttackHyperArmor(PoiseHandle);
	}
	PoiseHandle = FTerHyperArmorHandle();
	ActivePoise.Reset();
}

void UTerGameplayAbility_Attack::OnChargeInputAccepted()
{
	UTerChargeComboComponent* Combo = Cast<UTerChargeComboComponent>(ActiveCombo.Get());
	const UTerAttackMotionData* AttackData = AttackContext.AttackData.Get();
	const UTerAttackChargeData* ChargeData = AttackData ? AttackData->ChargeData.Get() : nullptr;
	if (!IsActive() || !Combo || Combo->GetActionState() != TerPlayerTags::State_Action_ChargeInput)
	{
		return;
	}
	if (!ChargeData || !ChargeData->ChargeMotion || !ChargeData->ChargeMotion->StartMotion ||
		!ChargeData->ChargeMotion->LoopMotion || !ChargeData->ChargeAttack || !ChargeData->ChargeAttack->Montage ||
		!Combo->BeginCharge())
	{
		OnMontageCancelled();
		return;
	}
	if (!IsActive() || !Combo->IsChargeActive())
	{
		return;
	}
	ApplyPoiseMultiplier(0.5f);
	// Audio time is undilated and stops while the world is paused.
	ChargeState.StartTime = GetWorld()->GetAudioTimeSeconds();
	ChargeState.bBurstStarted = true;
	if (TerPlayerBurstEvents::GetNumber(AttackContext.AttackTag) > 0) bBurstExecutionStarted = true;
	NotifyBurstCharge(TerPlayerEventTags::Burst_ChargeStarted);
	if (!IsActive() || !Combo->IsChargeActive()) return;
	if (CurrentActorInfo->IsLocallyControlled() && UGameplayMessageSubsystem::HasInstance(this))
	{
		UGameplayMessageSubsystem::Get(this).BroadcastMessage(
			TerPlayerTags::UI_Burst_ChargeStarted, FTerPlayerUIEmptyMessage());
	}
	if (!IsActive() || !Combo->IsChargeActive())
	{
		return;
	}
	BroadcastBurstProgress();
	if (!IsActive() || !Combo->IsChargeActive())
	{
		return;
	}
	TerGameplayAbilityAttackPrivate::SetWeaponPresentationState(GetAvatarActorFromActorInfo(), AttackContext.EquipmentSlot,
		ETerWeaponPresentationState::Action, AttackData, ChargeData->ChargeMotion->SocketName);
	Combo->PlayChargeMotion(this, ChargeData->ChargeMotion);
	if (!IsActive() || !Combo->IsChargeActive())
	{
		return;
	}
	PlayChargeSound(false);
	ChargeState.ProgressTicker = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &ThisClass::TickChargeProgress), 0.02f);
}

void UTerGameplayAbility_Attack::OnChargeCompleted()
{
	if (UTerChargeComboComponent* Combo = Cast<UTerChargeComboComponent>(ActiveCombo.Get()); IsActive() && Combo)
	{
		FTSTicker::GetCoreTicker().RemoveTicker(ChargeState.ProgressTicker);
		ChargeState.ProgressTicker.Reset();
		if (!Combo->IsChargeComplete())
		{
			Combo->CompleteCharge();
			PlayChargeSound(true);
			if (APawn* Pawn = Cast<APawn>(GetAvatarActorFromActorInfo()))
			{
				FTerScreenEffectRequest Request;
				Request.Instigator = Pawn;
				Request.Target = Pawn;
				Request.EntryTag = TerCameraTags::ScreenEffect_Player_Charge_Charged;
				UTerScreenEffectFunctions::PlayScreenEffect(Request);
			}
			NotifyBurstCharge(TerPlayerEventTags::Burst_ChargeCompleted);
		}
		BroadcastBurstProgress();
	}
}

void UTerGameplayAbility_Attack::PlayChargeSound(const bool bComplete)
{
	StopChargeSound();
	const ATerCharacter* Character = Cast<ATerCharacter>(GetAvatarActorFromActorInfo());
	if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(this); Sound && Character)
	{
		if (bComplete)
		{
			Sound->PlayAtLocation(TerSoundTags::Player_ChargeEnd, Character->GetActorLocation(), GetAvatarActorFromActorInfo());
		}
		else
		{
			UAudioComponent* Component = Sound->SpawnAtLocation(TerSoundTags::Player_ChargeStart, Character->GetActorLocation());
			ChargeState.SoundComponent = Component;
			const UTerAttackMotionData* AttackData = AttackContext.AttackData.Get();
			const UTerAttackChargeData* ChargeData = AttackData ? AttackData->ChargeData.Get() : nullptr;
			const bool bMatchDuration = Character->SoundData && Character->SoundData->ChargeStart.bMatchChargeDuration;
			if (Component && Component->Sound && ChargeData && bMatchDuration)
			{
				const float Duration = Component->Sound->GetDuration();
				if (FMath::IsFinite(Duration) && Duration > 0.0f)
				{
					Component->SetPitchMultiplier(Duration / FMath::Max(0.01f, ChargeData->ChargeDuration));
				}
			}
		}
	}
}

void UTerGameplayAbility_Attack::StopChargeSound()
{
	if (UAudioComponent* Component = ChargeState.SoundComponent.Get())
	{
		Component->Stop();
	}
	ChargeState.SoundComponent.Reset();
}

bool UTerGameplayAbility_Attack::TickChargeProgress(float DeltaTime)
{
	const UTerChargeComboComponent* Combo = Cast<UTerChargeComboComponent>(ActiveCombo.Get());
	const UTerAttackMotionData* AttackData = AttackContext.AttackData.Get();
	const UTerAttackChargeData* ChargeData = AttackData ? AttackData->ChargeData.Get() : nullptr;
	if (!ChargeState.bBurstStarted || !IsActive() || !Combo || !Combo->IsChargeActive() || !ChargeData)
	{
		ChargeState.ProgressTicker.Reset();
		return false;
	}
	if (GetWorld()->IsPaused())
	{
		return true;
	}
	if (GetWorld()->GetAudioTimeSeconds() - ChargeState.StartTime >= FMath::Max(0.01f, ChargeData->ChargeDuration))
	{
		OnChargeCompleted();
		return false;
	}
	BroadcastBurstProgress();
	return ChargeState.ProgressTicker.IsValid();
}

void UTerGameplayAbility_Attack::BroadcastBurstProgress()
{
	const UTerChargeComboComponent* Combo = Cast<UTerChargeComboComponent>(ActiveCombo.Get());
	const UTerAttackMotionData* AttackData = AttackContext.AttackData.Get();
	const UTerAttackChargeData* ChargeData = AttackData ? AttackData->ChargeData.Get() : nullptr;
	if (!ChargeState.bBurstStarted || !IsActive() || !Combo || !Combo->IsChargeActive() || !ChargeData)
	{
		return;
	}
	FTerPlayerUIBurstProgressMessage Message;
	Message.Progress = Combo->IsChargeComplete() ? 1.0f : FMath::Clamp(
		static_cast<float>(GetWorld()->GetAudioTimeSeconds() - ChargeState.StartTime) / FMath::Max(0.01f, ChargeData->ChargeDuration),
		0.0f, 1.0f);
	if (ChargeState.Sheath.IsValid()) ChargeState.Sheath->UpdateCharge(Message.Progress);
	if (CurrentActorInfo->IsLocallyControlled() && UGameplayMessageSubsystem::HasInstance(this))
	{
		UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerPlayerTags::UI_Burst_ProgressChanged, Message);
	}
}

void UTerGameplayAbility_Attack::EndBurstCharge(bool bBurstExecuted)
{
	if (ChargeState.Sheath.IsValid())
	{
		if (bBurstExecuted) ChargeState.Sheath->ArmRelease();
		else ChargeState.Sheath->CancelCharge();
		ChargeState.Sheath.Reset();
	}
	FTSTicker::GetCoreTicker().RemoveTicker(ChargeState.ProgressTicker);
	ChargeState.ProgressTicker.Reset();
	StopChargeSound();
	if (!ChargeState.bBurstStarted)
	{
		return;
	}
	ChargeState.bBurstStarted = false;
	if (CurrentActorInfo->IsLocallyControlled() && UGameplayMessageSubsystem::HasInstance(this))
	{
		FTerPlayerUIBurstEndedMessage Message;
		Message.bBurstExecuted = bBurstExecuted;
		UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerPlayerTags::UI_Burst_ChargeEnded, Message);
	}
}

void UTerGameplayAbility_Attack::OnChargeReleased(float TimeHeld)
{
	UTerChargeComboComponent* Combo = Cast<UTerChargeComboComponent>(ActiveCombo.Get());
	if (!IsActive() || !Combo || !Combo->IsChargeActive())
	{
		return;
	}
	const double Now = GetWorld()->GetAudioTimeSeconds();
	const UTerAttackMotionData* AttackData = AttackContext.AttackData.Get();
	const UTerAttackChargeData* ChargeData = AttackData ? AttackData->ChargeData.Get() : nullptr;
	const bool bCharged = ChargeData && Combo->GetActionState() == TerPlayerTags::State_Action_Charge &&
		(Combo->IsChargeComplete() || Now - ChargeState.StartTime >= FMath::Max(0.01f, ChargeData->ChargeDuration));
	const UTerAttackMotionData* ReleasedAttack = bCharged ? ChargeData->ChargeAttack.Get() : AttackData;
	const FTerEquipmentSlot EquipmentSlot = TerGameplayAbilityAttackPrivate::ResolveEquipmentSlot(AttackContext.AttackTag, ReleasedAttack);
	const FGameplayTag RequiredEquippedTag = TerGameplayAbilityAttackPrivate::GetRequiredEquippedTag(EquipmentSlot);
	const UAbilitySystemComponent* AbilitySystem = GetAbilitySystemComponentFromActorInfo();
	if (!ReleasedAttack || !ReleasedAttack->Montage || !RequiredEquippedTag.IsValid() ||
		!TerGameplayAbilityAttackPrivate::IsBurstUnlocked(AttackContext.AttackTag, AbilitySystem) ||
		!TerGameplayAbilityAttackPrivate::IsStrongAttackUnlocked(AttackContext.AttackTag, AbilitySystem) ||
		!AbilitySystem || !AbilitySystem->HasMatchingGameplayTag(RequiredEquippedTag))
	{
		OnMontageCancelled();
		return;
	}
	if (bCharged)
	{
		OnChargeCompleted();
	}
	BroadcastBurstProgress();
	if (!IsActive() || !Combo->IsChargeActive())
	{
		return;
	}
	ClearPoiseMultiplier();
	StopChargeSound();
	Combo->StopChargeMotion();
	RestoreChargeRootMotion();
	FTSTicker::GetCoreTicker().RemoveTicker(ChargeState.ProgressTicker);
	ChargeState.ProgressTicker.Reset();
	Combo->BeginReleasedAttack(AttackInput, bCharged);
	if (!IsActive() || ActiveCombo.Get() != Combo)
	{
		return;
	}
	SetActiveAttack(AttackContext.AttackTag, ReleasedAttack);
	if (!IsActive() || ActiveCombo.Get() != Combo)
	{
		return;
	}
	TerGameplayAbilityAttackPrivate::RefreshBurstState(
		GetOwningActorFromActorInfo(),
		GetAbilitySystemComponentFromActorInfo(),
		AttackContext.AttackTag,
		ReleasedAttack,
		ActiveBurstSlotUpgradeModules,
		ActiveBurstModifiers);
	AttackContext.EquipmentSlot = EquipmentSlot;
	PlayAttackMontage();
}

void UTerGameplayAbility_Attack::BeginAttackSpeed(const UTerAnimNotifyState_PlayerAttackSpeed* Source)
{
	if (!IsActive() || !Source || AttackSpeedWindow.IsValid() ||
		(bJumpAttackLanded && AttackContext.AttackTag != TerItemTags::Equipment_GreatSword_JumpStrongAttack))
	{
		return;
	}
	UAnimInstance* AnimInstance = CurrentActorInfo ? CurrentActorInfo->GetAnimInstance() : nullptr;
	UAnimMontage* Montage = GetCurrentMontage();
	FAnimMontageInstance* Instance = AnimInstance ? AnimInstance->GetActiveInstanceForMontage(Montage) : nullptr;
	if (!Instance || !FMath::IsFinite(Instance->GetPlayRate()) || Instance->GetPlayRate() <= 0.0f)
	{
		return;
	}
	if (AttackSpeedMontage.Get() != Montage || AttackSpeedMontageInstanceId != Instance->GetInstanceID())
	{
		ResetAttackSpeed();
		AttackSpeedMontage = Montage;
		AttackSpeedMontageInstanceId = Instance->GetInstanceID();
		AttackSpeedBaseRate = Instance->GetPlayRate();
	}
	float Multiplier = 1.0f;
	if (const UAbilitySystemComponent* AbilitySystem = GetAbilitySystemComponentFromActorInfo();
		AbilitySystem && AbilitySystem->HasAttributeSetForAttribute(UTerPlayerAttributeSet::GetAttackSpeedMultiplierAttribute()))
	{
		Multiplier = AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetAttackSpeedMultiplierAttribute());
	}
	const float Influence = FMath::IsFinite(Source->Influence) ? FMath::Clamp(Source->Influence, 0.0f, 1.0f) : 1.0f;
	const float TargetRate = AttackSpeedBaseRate * FMath::Lerp(1.0f, Multiplier, Influence);
	AttackSpeedWindow = Source;
	BlendAttackSpeed(FMath::IsFinite(TargetRate) && TargetRate > 0.0f ? TargetRate : AttackSpeedBaseRate,
		Source->BlendInDuration);
}

void UTerGameplayAbility_Attack::EndAttackSpeed(const UTerAnimNotifyState_PlayerAttackSpeed* Source)
{
	if (!Source || AttackSpeedWindow.Get() != Source)
	{
		return;
	}
	AttackSpeedWindow.Reset();
	BlendAttackSpeed(AttackSpeedBaseRate, Source->BlendOutDuration);
}

void UTerGameplayAbility_Attack::BlendAttackSpeed(const float TargetRate, const float Duration)
{
	if (AttackSpeedTask)
	{
		AttackSpeedTask->EndTask();
		AttackSpeedTask = nullptr;
	}
	UAnimInstance* AnimInstance = CurrentActorInfo ? CurrentActorInfo->GetAnimInstance() : nullptr;
	if (!AnimInstance || !AttackSpeedMontage.IsValid())
	{
		return;
	}
	AttackSpeedBlendStartRate = AnimInstance->Montage_GetPlayRate(AttackSpeedMontage.Get());
	AttackSpeedTargetRate = TargetRate;
	AttackSpeedBlendDuration = FMath::IsFinite(Duration) ? FMath::Max(0.0f, Duration) : 0.0f;
	AttackSpeedBlendElapsed = 0.0f;
	if (FMath::IsNearlyEqual(AttackSpeedBlendStartRate, TargetRate))
	{
		AttackSpeedBlendDuration = 0.0f;
	}
	if (AttackSpeedBlendDuration <= 0.0f)
	{
		UpdateAttackSpeed(0.0f);
		return;
	}
	AttackSpeedTask = UTerAbilityTask_AttackSpeed::Create(this);
	AttackSpeedTask->ReadyForActivation();
}

bool UTerGameplayAbility_Attack::UpdateAttackSpeed(const float DeltaTime)
{
	UAbilitySystemComponent* AbilitySystem = GetAbilitySystemComponentFromActorInfo();
	UAnimInstance* AnimInstance = CurrentActorInfo ? CurrentActorInfo->GetAnimInstance() : nullptr;
	FAnimMontageInstance* Instance = AnimInstance && AttackSpeedMontage.IsValid()
		? AnimInstance->GetActiveInstanceForMontage(AttackSpeedMontage.Get()) : nullptr;
	if (!IsActive() || !AbilitySystem || AbilitySystem->GetAnimatingAbility() != this || !Instance
		|| Instance->GetInstanceID() != AttackSpeedMontageInstanceId || Instance->IsStopped())
	{
		return false;
	}
	const USkeletalMeshComponent* Mesh = AnimInstance->GetSkelMeshComponent();
	if (AttackSpeedBlendDuration > 0.0f && (Mesh && Mesh->bPauseAnims))
	{
		return true;
	}
	const AActor* Avatar = GetAvatarActorFromActorInfo();
	AttackSpeedBlendElapsed += DeltaTime * (Avatar ? Avatar->CustomTimeDilation : 1.0f);
	const float Alpha = AttackSpeedBlendDuration > 0.0f
		? FMath::Clamp(AttackSpeedBlendElapsed / AttackSpeedBlendDuration, 0.0f, 1.0f) : 1.0f;
	const float Weight = Alpha * Alpha * (3.0f - 2.0f * Alpha);
	const float Rate = FMath::Lerp(AttackSpeedBlendStartRate, AttackSpeedTargetRate, Weight);
	if (!FMath::IsNearlyEqual(Instance->GetPlayRate(), Rate))
	{
		AbilitySystem->CurrentMontageSetPlayRate(Rate);
	}
	return Alpha < 1.0f;
}

void UTerGameplayAbility_Attack::ResetAttackSpeed()
{
	if (AttackSpeedTask)
	{
		AttackSpeedTask->EndTask();
		AttackSpeedTask = nullptr;
	}
	UAbilitySystemComponent* AbilitySystem = GetAbilitySystemComponentFromActorInfo();
	UAnimInstance* AnimInstance = CurrentActorInfo ? CurrentActorInfo->GetAnimInstance() : nullptr;
	FAnimMontageInstance* Instance = AnimInstance && AttackSpeedMontage.IsValid()
		? AnimInstance->GetActiveInstanceForMontage(AttackSpeedMontage.Get()) : nullptr;
	if (AbilitySystem && AbilitySystem->GetAnimatingAbility() == this && Instance
		&& Instance->GetInstanceID() == AttackSpeedMontageInstanceId
		&& !FMath::IsNearlyEqual(Instance->GetPlayRate(), AttackSpeedBaseRate))
	{
		AbilitySystem->CurrentMontageSetPlayRate(AttackSpeedBaseRate);
	}
	AttackSpeedWindow.Reset();
	AttackSpeedMontage.Reset();
	AttackSpeedMontageInstanceId = INDEX_NONE;
}

void UTerGameplayAbility_Attack::BeginAttackMovement(const UTerAnimNotifyState_PlayerAttackMovement* Source, float TotalDuration)
{
	if (!IsActive() || !Source || MovementState.Window.IsValid() || TerGameplayAbilityAttackPrivate::IsJumpAttack(AttackContext.AttackTag))
	{
		return;
	}
	ATerCharacter* Character = Cast<ATerCharacter>(GetAvatarActorFromActorInfo());
	UTerCharacterMovementComponent* Movement = Character ? Character->GetTerCharacterMovement() : nullptr;
	if (!Movement)
	{
		return;
	}
	if (Source->MovementType == ETerAttackMovementType::Airborne)
	{
		if (Movement->MovementMode != MOVE_Flying)
		{
			MovementState.Window = Source;
			Movement->SetMovementMode(MOVE_Flying);
		}
		return;
	}
	UAnimInstance* AnimInstance = CurrentActorInfo->GetAnimInstance();
	const UAnimMontage* Montage = GetCurrentMontage();
	if (!AnimInstance || !Montage || Source->MoveOffset.IsNearlyZero() || TotalDuration <= 0.0f)
	{
		return;
	}
	const float PlayRate = FMath::Abs(AnimInstance->Montage_GetPlayRate(Montage) * Montage->RateScale);
	if (PlayRate <= UE_SMALL_NUMBER)
	{
		return;
	}
	const float Duration = TotalDuration / PlayRate;
	const FVector MoveOffset = Character->GetActorForwardVector().GetSafeNormal2D() * Source->MoveOffset.X
		+ Character->GetActorRightVector().GetSafeNormal2D() * Source->MoveOffset.Y;
	MovementState.Window = Source;
	if (UTerPlayerCombatComponent* Combat = Character->GetPlayerCombatComponent())
	{
		MovementState.Combat = Combat;
		Combat->SetRootMotionSuppressed(ETerPlayerRootMotionSuppression::AttackMovement, true);
	}
	MovementState.Task = UAbilityTask_ApplyRootMotionConstantForce::ApplyRootMotionConstantForce(this,
		TEXT("AttackMovement"), MoveOffset.GetSafeNormal(), MoveOffset.Size() / Duration,
		Duration, false, nullptr, ERootMotionFinishVelocityMode::ClampVelocity, FVector::ZeroVector, 0.0f, true);
	MovementState.Task->ReadyForActivation();
}

void UTerGameplayAbility_Attack::EndAttackMovement(const UTerAnimNotifyState_PlayerAttackMovement* Source)
{
	if (!MovementState.Window.IsValid() || MovementState.Window.Get() != Source)
	{
		return;
	}
	MovementState.Window.Reset();
	ATerCharacter* Character = Cast<ATerCharacter>(GetAvatarActorFromActorInfo());
	UTerCharacterMovementComponent* Movement = Character ? Character->GetTerCharacterMovement() : nullptr;
	if (MovementState.Task)
	{
		MovementState.Task->EndTask();
		MovementState.Task = nullptr;
		if (Movement)
		{
			Movement->Velocity.X = 0.0;
			Movement->Velocity.Y = 0.0;
		}
	}
	if (UTerPlayerCombatComponent* Combat = MovementState.Combat.Get())
	{
		Combat->SetRootMotionSuppressed(ETerPlayerRootMotionSuppression::AttackMovement, false);
	}
	MovementState.Combat.Reset();
	if (Source->MovementType == ETerAttackMovementType::Airborne && Movement && Movement->MovementMode == MOVE_Flying)
	{
		Movement->SetMovementMode(MOVE_Falling);
	}
}

void UTerGameplayAbility_Attack::RestoreChargeRootMotion()
{
	if (UTerPlayerCombatComponent* Combat = ChargeState.Combat.Get())
	{
		Combat->SetRootMotionSuppressed(ETerPlayerRootMotionSuppression::Charge, false);
	}
	ChargeState.Combat.Reset();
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

	const bool bSendBurstEnd = bBurstExecutionStarted && !bBurstEndEventSent;
	const bool bBurstCompleted = IsAttackEndCompleted(bHasReachedBurstCanMove, bWasCancelled);
	bBurstEndEventSent = true;
	const FGameplayEventData BurstEndEvent = bSendBurstEnd ? MakeAttackEventData() : FGameplayEventData();
	// Attack end events (D124/D125) use the same classification; capture the type before the context resets below.
	const bool bSendAttackEnd = bAttackEndEventPending;
	bAttackEndEventPending = false;
	const FGameplayEventData AttackEndEvent = bSendAttackEnd ? MakeAttackEventData() : FGameplayEventData();
	const UTerAttackMotionData* EndedAttackData = AttackContext.AttackData.Get();
	const FGameplayTag AttackEndTag = bSendAttackEnd ? GetAttackEndEventTag(bBurstCompleted,
		EndedAttackData ? EndedAttackData->AttackType : ETerAttackType::Weak) : FGameplayTag();
	AActor* EventOwner = GetOwningActorFromActorInfo();
	const FTerEquipmentSlot EquipmentSlot = AttackContext.EquipmentSlot;
	ResetAttackSpeed();
	ClearPoiseMultiplier();
	EndBurstCharge(false);
	EndAttackMovement(MovementState.Window.Get());
	RestoreChargeRootMotion();
	if (UTerChargeComboComponent* ChargeCombo = Cast<UTerChargeComboComponent>(ActiveCombo.Get()))
	{
		ChargeCombo->StopChargeMotion();
	}
	StopJumpAttack();
	if (bWasCancelled)
	{
		if (ATerCharacter* Character = Cast<ATerCharacter>(GetAvatarActorFromActorInfo()))
		{
			Character->GetTerCharacterMovement()->StopJumpAttackLandingSlide();
		}
	}
	AttackContext.AttackData.Reset();
	ActiveBurstSlotUpgradeModules.Reset();
	FollowUpState.Attacks.Reset();
	FollowUpState.NextIndex = 0;
	AttackMontageTask = nullptr;
	AttackContext.AttackTag = FGameplayTag();
	AttackContext.EquipmentSlot = FTerEquipmentSlot();
	if (UTerPlayerAttackComponent* Trace = ActiveTrace.Get())
	{
		Trace->OnTraceHit.RemoveDynamic(this, &ThisClass::HandleAttackTraceHit);
		Trace->OnArmorTraceHit.RemoveDynamic(this, &ThisClass::HandleArmorTraceHit);
		Trace->OnTraceStarted.RemoveAll(this);
		Trace->OnTraceEnded.RemoveAll(this);
		Trace->EndTrace();
	}
	ActiveTrace.Reset();
	ResetAttackTraceHits();
	AttackContext.AttackTag = FGameplayTag();
	AttackContext.HitValues = FTerAttackHitValues();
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
			Character->GetTerCharacterMovement()->EndAttackAimGuide();
		}
		Combo->OnTransitionReady.RemoveAll(this);
		Combo->OnCanMove.RemoveAll(this);
		Combo->OnMovementRequested.RemoveAll(this);
		if (UTerAttackAreaComponent* Area = Combo->GetOwner()->FindComponentByClass<UTerAttackAreaComponent>())
		{
			Area->EndArea();
		}
	}
	UAbilitySystemComponent* AbilitySystem = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
	if (bSendBurstEnd)
	{
		UTerPlayerEventLibrary::SendPlayerGameplayEvent(EventOwner,
			TerPlayerBurstEvents::GetNumberedTag(bBurstCompleted ? TerPlayerEventTags::Burst_Ended_Completed.GetTag() :
				TerPlayerEventTags::Burst_Ended_Cancelled.GetTag(), static_cast<int32>(BurstEndEvent.EventMagnitude)), BurstEndEvent);
	}
	if (bSendAttackEnd)
	{
		UTerPlayerEventLibrary::SendPlayerGameplayEvent(EventOwner, AttackEndTag, AttackEndEvent);
	}
	const FGameplayAbilitySpecHandle NextAbility = Combo ? Combo->FinishAttack(bWasCancelled) : FGameplayAbilitySpecHandle();
	const bool bHandoffSucceeded = Combo && AbilitySystem && NextAbility.IsValid() &&
		AbilitySystem->TryActivateAbility(NextAbility) && Combo->GetActionState().IsValid();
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
		TerGameplayAbilityAttackPrivate::SetWeaponPresentationState(
			Avatar, EquipmentSlot, ETerWeaponPresentationState::Stowed);
	}
}

FTerAttackHitValues UTerGameplayAbility_Attack::ResolveHitValues(const UTerAttackMotionData& AttackData, const float ImpactPower)
{
	FTerAttackHitValues Values;
	Values.DamageMultiplier = FMath::IsFinite(AttackData.DamageSettings.DamageMultiplier)
		? FMath::Max(0.0f, AttackData.DamageSettings.DamageMultiplier) : 0.0f;
	Values.PoiseDamage = FMath::IsFinite(ImpactPower) && FMath::IsFinite(AttackData.DamageSettings.PoiseDamageMultiplier)
		? FMath::Max(0.0f, ImpactPower) * FMath::Max(0.0f, AttackData.DamageSettings.PoiseDamageMultiplier) : 0.0f;

	return Values;
}

void UTerGameplayAbility_Attack::SetActiveAttack(const FGameplayTag& AttackTag, const UTerAttackMotionData* AttackData)
{
	AttackContext.AttackTag = AttackTag;
	AttackContext.AttackData = AttackData;
	if (UTerComboComponent* Combo = UTerComboComponent::FindActiveCombo(GetAvatarActorFromActorInfo()))
	{
		// on the player while the attack state lasts (a detail tag); a burst follow-up (PlayFollowUpAttack advanced the list) also
		// carries "<attack tag>.FollowUp"
		Combo->SetCurrentAttackTag(AttackTag, FollowUpState.NextIndex > 0);
	}
	const UAbilitySystemComponent* AbilitySystem = GetAbilitySystemComponentFromActorInfo();
	const float ImpactPower = AbilitySystem ? AbilitySystem->GetNumericAttribute(
		UTerPlayerAttributeSet::GetImpactPowerAttribute()) : 0.0f;
	AttackContext.HitValues = AttackData ? ResolveHitValues(*AttackData, ImpactPower) : FTerAttackHitValues();
}

void UTerGameplayAbility_Attack::HandleAttackTraceHit(const FHitResult& HitResult, FGameplayTag ReactionStageOverride, ETerHitStopOverride HitStopOverride)
{
	if (!IsActive() || !HitResult.GetActor() ||
		(bJumpAttackLanded && AttackContext.AttackTag != TerItemTags::Equipment_GreatSword_JumpStrongAttack))
	{
		return;
	}
	
	const UTerAttackMotionData* AttackData = AttackContext.AttackData.Get();
	if (!AttackData) return;

	AActor* Avatar = GetAvatarActorFromActorInfo();
	FTerCombatHitDispatchParams Params;
	Params.SourceAbilitySystem = GetAbilitySystemComponentFromActorInfo();
	Params.SourceObject = GetAttackWeapon();
	Params.Target = HitResult.GetActor();
	Params.SwingTargetState = MakeShared<FTerCombatSwingTargetState>();
	SwingTargetStates.Add(Params.Target, Params.SwingTargetState);
	Params.HitResult = HitResult;
	Params.HitId = AttackContext.AttackTag.GetTagName();
	Params.AttackSource = TerCombatGameplayTags::AttackSource_Player;
	Params.bHitStop = TerHitStop::Resolve(HitStopOverride, AttackData->DamageSettings.bHitStop);
	Params.AttackDirection = Avatar ? HitResult.GetActor()->GetActorLocation() - Avatar->GetActorLocation() : FVector::ZeroVector;
	Params.bCanBeGuarded = true;
	Params.AttackPowerMultiplier = AttackContext.HitValues.DamageMultiplier * ActiveBurstModifiers.DamageMultiplier;;
	Params.PoiseDamage = AttackContext.HitValues.PoiseDamage * ActiveBurstModifiers.PoiseDamageMultiplier;;
	if (const UTerPlayerAttackComponent* Trace = ActiveTrace.Get())
	{
		Params.AttackPowerMultiplier *= Trace->GetDamageMultiplier();
		Params.PoiseDamage *= Trace->GetDamageMultiplier();
		Params.HitVFX = Trace->GetHitVFX();
	}
	Params.AttackType = AttackData->AttackType;
	Params.HitScreenEffectOverride = AttackData->HitScreenEffectOverride;
	Params.ReactionStage = TerCombatReactionStages::ResolveOverride(ReactionStageOverride, AttackData->DamageSettings.ReactionStage);
	const UTerWeaponPresentationComponent* Presentation = Avatar
		? Avatar->FindComponentByClass<UTerWeaponPresentationComponent>() : nullptr;
	const ATerPresentationActor* Weapon = Presentation ? Presentation->GetPresentedActor(AttackContext.EquipmentSlot) : nullptr;
	Params.AttackVFXActor = Presentation ? Presentation->GetPresentedActor(AttackContext.EquipmentSlot) : nullptr;
	TWeakObjectPtr<UTerAttackSoundComponent> AttackSound = Weapon
		? Weapon->FindComponentByClass<UTerAttackSoundComponent>() : nullptr;
	TWeakObjectPtr<UTerDamageReceiverComponent> Receiver = Params.Target->FindComponentByClass<UTerDamageReceiverComponent>();
	bool bContactHit = !Receiver.IsValid();
	FDelegateHandle ResolutionHandle;
	if (Receiver.IsValid())
	{
		ResolutionHandle = Receiver->OnCombatResolved.AddLambda(
			[&Params, &bContactHit](const FTerGameplayEffectContext& Context,
				const FTerCombatHitData& HitData, const FTerDamageResolution& Resolution)
			{
				if (Context.GetOriginalInstigatorAbilitySystemComponent() == Params.SourceAbilitySystem
					&& HitData.GetHitId() == Params.HitId)
				{
					bContactHit = Resolution.DefenseResult != ETerDamageDefenseResult::Dodged;
				}
			});
	}
	const bool bResolved = FTerCombatHitDispatcher::Dispatch(Params);
	if (Receiver.IsValid())
	{
		Receiver->OnCombatResolved.Remove(ResolutionHandle);
	}
	if (bResolved && bContactHit && !Params.Target->IsA<ATerBreakableActor>())
	{
		if (UTerPlayerAttackComponent* Trace = ActiveTrace.Get())
		{
			Trace->ConfirmScratchHit(Params.Target);
		}
	}
	if (bResolved && bContactHit && AttackSound.IsValid())
	{
		AttackSound->PlayHitSound(HitResult.ImpactPoint);
	}
}

void UTerGameplayAbility_Attack::HandleAttackTraceStarted(const FVector& Base, const FVector& Tip)
{
	ResetAttackTraceHits();
}

void UTerGameplayAbility_Attack::ResetAttackTraceHits()
{
	SwingTargetStates.Reset();
}

void UTerGameplayAbility_Attack::HandleArmorTraceHit(const FHitResult& HitResult, FGameplayTag ReactionStageOverride, ETerHitStopOverride HitStopOverride)
{
	if (!IsActive() || !HitResult.GetActor() ||
		(bJumpAttackLanded && AttackContext.AttackTag != TerItemTags::Equipment_GreatSword_JumpStrongAttack))
	{
		return;
	}
	const TSharedPtr<FTerCombatSwingTargetState>* State = SwingTargetStates.Find(HitResult.GetActor());
	if (!State || !State->IsValid() || !(*State)->bHasArmorDamage)
	{
		return;
	}
	AActor* Avatar = GetAvatarActorFromActorInfo();
	FTerCombatHitDispatchParams Params;
	Params.SourceAbilitySystem = GetAbilitySystemComponentFromActorInfo();
	Params.SourceObject = GetAttackWeapon();
	Params.Target = HitResult.GetActor();
	Params.HitResult = HitResult;
	Params.HitId = AttackContext.AttackTag.GetTagName();
	Params.AttackDirection = Avatar ? Params.Target->GetActorLocation() - Avatar->GetActorLocation() : FVector::ZeroVector;
	Params.bArmorOnly = true;
	Params.AttackSource = TerCombatGameplayTags::AttackSource_Player;
	if (const UTerPlayerAttackComponent* Trace = ActiveTrace.Get())
	{
		Params.HitVFX = Trace->GetHitVFX();
	}
	if (const UTerAttackMotionData* AttackData = AttackContext.AttackData.Get())
	{
		Params.AttackType = AttackData->AttackType;
		Params.bHitStop = TerHitStop::Resolve(HitStopOverride, AttackData->DamageSettings.bHitStop);
		Params.ReactionStage = TerCombatReactionStages::ResolveOverride(ReactionStageOverride, AttackData->DamageSettings.ReactionStage);
	}
	Params.SwingTargetState = *State;
	FTerCombatHitDispatcher::Dispatch(Params);
}

void UTerGameplayAbility_Attack::OnTransitionReady()
{
	if (AttackContext.AttackTag == TerItemTags::Equipment_GreatSword_JumpStrongAttack)
	{
		if (!bJumpAttackLanded)
		{
			return;
		}
	}
	else if (TerGameplayAbilityAttackPrivate::IsJumpAttack(AttackContext.AttackTag))
	{
		const ATerCharacter* Character = Cast<ATerCharacter>(GetAvatarActorFromActorInfo());
		if (bJumpAttackLanded || !Character || !Character->GetTerCharacterMovement()->CanStartJumpAttack())
		{
			if (UTerComboComponent* Combo = ActiveCombo.Get())
			{
				Combo->EndAirCombo();
			}
			return;
		}
	}
	UTerComboComponent* Combo = ActiveCombo.Get();
	if (FollowUpState.Attacks.IsValidIndex(FollowUpState.NextIndex) && Combo && Combo->GetPendingAbility() == CurrentSpecHandle &&
		!Combo->GetActionWindows().HasTagExact(TerPlayerTags::Phase_Attack_CanMove) &&
		TerGameplayAbilityAttackPrivate::IsBurstFollowUpUnlocked(AttackContext.AttackTag, GetAbilitySystemComponentFromActorInfo()))
	{
		const UTerAttackMotionData* FollowUpAttack = FollowUpState.Attacks[FollowUpState.NextIndex++];
		PlayFollowUpAttack(FollowUpAttack);
		return;
	}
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
	if (AttackContext.AttackTag == TerItemTags::Equipment_GreatSword_JumpStrongAttack && !bJumpAttackLanded)
	{
		return;
	}
	bHasReachedBurstCanMove = true;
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
	if (TerGameplayAbilityAttackPrivate::IsJumpAttack(AttackContext.AttackTag) && !bJumpAttackLanded)
	{
		ATerCharacter* Character = Cast<ATerCharacter>(GetAvatarActorFromActorInfo());
		UTerCharacterMovementComponent* Movement = Character ? Character->GetTerCharacterMovement() : nullptr;
		if (Movement && Movement->IsMovingOnGround())
		{
			OnJumpAttackLanded(FHitResult());
			return;
		}
		else if (!Movement || !Movement->IsFalling())
		{
			OnMontageCancelled();
			return;
		}
		if (AttackContext.AttackTag == TerItemTags::Equipment_GreatSword_JumpStrongAttack && Movement)
		{
			if (Instance->GetCurrentSection() == TerGameplayAbilityAttackPrivate::JumpLoopSection)
			{
				Movement->StartJumpAttackDescent();
			}
			const float EndStartHeight = FMath::Max(0.0f, Movement->GetLocomotionData()->JumpAttackEndStartHeight);
			float Height;
			if (!bStrongJumpAttackEndStarted && Movement->IsJumpAttackDescending() && EndStartHeight > 0.0f &&
				Movement->GetJumpAttackHeight(Height) && Height <= EndStartHeight)
			{
				StartStrongJumpAttackEnd();
			}
		}
	}
	if (Instance->IsPlaying())
	{
		return;
	}
	if (AttackContext.AttackTag == TerItemTags::Equipment_GreatSword_JumpStrongAttack && !bJumpAttackLanded)
	{
		return;
	}
	GetWorld()->GetTimerManager().ClearTimer(MontageEndTimer);
	OnMontageCompleted();
}

void UTerGameplayAbility_Attack::StopJumpAttack()
{
	if (UTerPlayerCombatComponent* Combat = JumpAttackCombat.Get())
	{
		Combat->SetRootMotionSuppressed(ETerPlayerRootMotionSuppression::JumpAttack, false);
	}
	JumpAttackCombat.Reset();
	if (ATerCharacter* Character = Cast<ATerCharacter>(GetAvatarActorFromActorInfo()))
	{
		Character->LandedDelegate.RemoveDynamic(this, &ThisClass::OnJumpAttackLanded);
		Character->GetTerCharacterMovement()->EndJumpAttack(false);
	}
}

void UTerGameplayAbility_Attack::OnJumpAttackLanded(const FHitResult& Hit)
{
	if (!IsActive() || bJumpAttackLanded || !TerGameplayAbilityAttackPrivate::IsJumpAttack(AttackContext.AttackTag))
	{
		return;
	}
	bJumpAttackLanded = true;
	if (UTerComboComponent* Combo = ActiveCombo.Get())
	{
		Combo->EndAirCombo();
	}
	if (AttackContext.AttackTag == TerItemTags::Equipment_GreatSword_JumpStrongAttack)
	{
		if (ATerCharacter* Character = Cast<ATerCharacter>(GetAvatarActorFromActorInfo()))
		{
			Character->GetTerCharacterMovement()->EndJumpAttack(true);
		}
		StopJumpAttack();
		StartStrongJumpAttackEnd();
		return;
	}
	OnMontageCompleted();
}

void UTerGameplayAbility_Attack::StartStrongJumpAttackEnd()
{
	if (bStrongJumpAttackEndStarted)
	{
		return;
	}
	bStrongJumpAttackEndStarted = true;
	if (UAbilitySystemComponent* AbilitySystem = GetAbilitySystemComponentFromActorInfo())
	{
		AbilitySystem->CurrentMontageJumpToSection(TerGameplayAbilityAttackPrivate::JumpEndSection);
	}
}

void UTerGameplayAbility_Attack::OnMontageCompleted()
{
	if (AttackContext.AttackTag == TerItemTags::Equipment_GreatSword_JumpStrongAttack && !bJumpAttackLanded)
	{
		return;
	}
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UTerGameplayAbility_Attack::OnMontageCancelled()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}
