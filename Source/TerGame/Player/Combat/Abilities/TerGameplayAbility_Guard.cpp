#include "TerGameplayAbility_Guard.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Camera/ScreenEffect/TerScreenEffect.h"
#include "Camera/TerCameraTags.h"
#include "Character/TerCharacter.h"
#include "Character/TerPresentationMesh.h"
#include "Combat/Component/TerGuardEffectComponent.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "GameFramework/RootMotionSource.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Items/Fragment/TerItemFragment_AnimationData.h"
#include "Items/TerItemDefinition.h"
#include "Player/Combat/Combo/TerComboComponent.h"
#include "Player/Combat/Data/TerGuardMotionData.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#include "Player/Component/TerEquipmentManagerComponent.h"
#include "Player/Component/TerWeaponPresentationComponent.h"
#include "Player/TerPlayerState.h"
#include "Player/TerPlayerTags.h"
#include "Sound/TerSoundSubsystem.h"
#include "Sound/TerSoundTags.h"
#include "System/TerUtilLibrary.h"
#include "TimerManager.h"
#include "TransformMotion/TerPresentationActor.h"
#include "VFX/TerAfterimagePreset.h"
#include "VFX/TerPlayerAfterimageComponent.h"

UTerGameplayAbility_Guard::UTerGameplayAbility_Guard()
{
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Rest);
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalOnly;
	SetAssetTags(FGameplayTagContainer(TerPlayerTags::State_Action_Guard));
	ActivationOwnedTags.AddTag(TerPlayerTags::State_Action_Guard);
	ActivationBlockedTags.AddTag(TerPlayerTags::State_Action_Dash);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_Dead);
	ActivationBlockedTags.AddTag(TerCombatGameplayTags::State_GuardStun);
	CancelAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_UseItem);
	CancelAbilitiesWithTag.AddTag(TerPlayerTags::State_Action_Interact);
}

bool UTerGameplayAbility_Guard::CanCancelIntoRide() const
{
	const UTerPlayerCombatComponent* Combat = ActiveCombat.Get();
	const bool bPerfectGuardTail = Combat && LastPerfectGuardMontage.IsValid()
		&& Combat->GetActiveCanMoveReactionMontage() == LastPerfectGuardMontage.Get();
	return bPerfectGuardRideCancel && Combat && !Combat->IsDead() && !Combat->IsReacting()
		&& HeavyKnockbackPhase == EHeavyKnockbackPhase::None
		&& (Combat->GetActiveGuardReaction() == ETerCombatReaction::PerfectGuard || bPerfectGuardTail || bReleasing);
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
	const UTerPlayerCombatComponent* Combat = Character ? Character->GetPlayerCombatComponent() : nullptr;
	FTerEquipmentSlot EquipmentSlot = FTerEquipmentSlot();
	return Movement && Movement->IsMovingOnGround() && !Movement->IsDashing() && Combo && Combo->CanDash() &&
		Combat && Combat->CanEnterGuard() && ResolveGuardMotion(ActorInfo, EquipmentSlot);
}

void UTerGameplayAbility_Guard::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	ATerCharacter* Character = Cast<ATerCharacter>(ActorInfo->AvatarActor.Get());
	UTerComboComponent* Combo = Character ? Character->GetComboComponent() : nullptr;
	UTerPlayerCombatComponent* Combat = Character ? Character->GetPlayerCombatComponent() : nullptr;
	UAnimInstance* AnimInstance = ActorInfo->GetAnimInstance();
	FTerEquipmentSlot EquipmentSlot = FTerEquipmentSlot();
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
	if (!Combat->TryInterruptReactionForGuard())
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ActiveCombat = Combat;
	Combat->StopHitRecoveryMontage();
	GuardAnimInstance = AnimInstance;
	ActiveGuardMotion = GuardMotion;
	Combat->SetGuardMotionData(GuardMotion);
	ActiveEquipmentSlot = EquipmentSlot;
	// Guard reactions play this weapon's motions; monsters keep their component montages.
	PreparePerfectGuardMontage();
	PrepareGuardHitMontage();
	Combat->SetHeavyGuardHitMontage(GuardMotion->HeavyGuardHitMontage);
	Combat->OnReactionRequested.AddUniqueDynamic(this, &ThisClass::HandleCombatReaction);
	Combat->OnReactionFinished.AddUniqueDynamic(this, &ThisClass::HandleCombatReactionFinished);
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

	ClosePerfectGuardWindow();
	EndGuardPushback();
	StopLightGuardHitMontage();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(HeavyGuardEndTimer);
	}
	StopHeavyGuardCameraEffect();
	SetGuarding(false);
	if (UTerPlayerCombatComponent* Combat = ActiveCombat.Get())
	{
		Combat->OnReactionRequested.RemoveDynamic(this, &ThisClass::HandleCombatReaction);
		Combat->OnReactionFinished.RemoveDynamic(this, &ThisClass::HandleCombatReactionFinished);
		Combat->StopGuardReaction();
		Combat->ClearStateWindows(TerCombatGameplayTags::State_GuardRecovery);
		Combat->SetReactionMontageOverride(ETerCombatReaction::PerfectGuard, nullptr);
		Combat->SetReactionMontageOverride(ETerCombatReaction::GuardHit, nullptr);
		Combat->SetHeavyGuardHitMontage(nullptr);
		Combat->SetGuardMotionData(nullptr);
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
		: nullptr; Presentation && ActiveEquipmentSlot.IsValid())
	{
		Presentation->SetWeaponPresentationState(ActiveEquipmentSlot, ETerWeaponPresentationState::Stowed);
	}

	ActiveCombat.Reset();
	GuardAnimInstance.Reset();
	PreparedPerfectGuardMontage.Reset();
	ActiveGuardMotion = nullptr;
	ActiveEquipmentSlot = FTerEquipmentSlot();
	bReleasing = false;
	bReleasePending = false;
	bRecentPerfectGuard = false;
	bPerfectGuardRideCancel = false;
	HeavyKnockbackPhase = EHeavyKnockbackPhase::None;
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UTerGameplayAbility_Guard::InputPressed(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo)
{
	if (HeavyKnockbackPhase == EHeavyKnockbackPhase::Recovery)
	{
		// Re-entering waits for the heavy knockback motion to finish.
		return;
	}
	if (bReleasePending)
	{
		bReleasePending = false;
		OpenPerfectGuardWindow();
		return;
	}
	if (!bReleasing)
	{
		if (bGuarding)
		{
			OpenPerfectGuardWindow();
		}
		return;
	}

	// Keep the existing resume motion choice; Perfect Guard timing follows the new input independently.
	const UAbilitySystemComponent* AbilitySystem = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	const bool bResume = !bRecentPerfectGuard && AbilitySystem;

	EnterGuard(!bResume);
}

void UTerGameplayAbility_Guard::InputReleased(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo)
{
	ClosePerfectGuardWindow();
	if (bGuarding)
	{
		ReleaseGuard();
	}
}

const UTerGuardMotionData* UTerGameplayAbility_Guard::ResolveGuardMotion(
	const FGameplayAbilityActorInfo* ActorInfo,
	FTerEquipmentSlot& OutEquipmentSlot)
{
	OutEquipmentSlot = FTerEquipmentSlot();
	const ATerPlayerState* PlayerState = Cast<ATerPlayerState>(ActorInfo ? ActorInfo->OwnerActor.Get() : nullptr);
	const UTerEquipmentManagerComponent* Equipment = PlayerState ? PlayerState->GetEquipmentManagerComponent() : nullptr;
	if (!Equipment)
	{
		return nullptr;
	}

	const UTerItemDefinition* ItemDefinition = Equipment->GetItemDefinition(TerEquipmentSlots::Katana);
	const UTerItemFragment_AnimationData* AnimationData = ItemDefinition
		? ItemDefinition->FindFragment<UTerItemFragment_AnimationData>()
		: nullptr;
	const UTerGuardMotionData* GuardMotion = AnimationData ? AnimationData->GuardMotionData.Get() : nullptr;
	if (GuardMotion && GuardMotion->StartMontage && GuardMotion->EndMontage)
	{
		OutEquipmentSlot = TerEquipmentSlots::Katana;
		return GuardMotion;
	}
	return nullptr;
}

void UTerGameplayAbility_Guard::EnterGuard(const bool bPlayStartMontage, const bool bAllowPerfectGuardWindow)
{
	bPerfectGuardRideCancel = false;
	bReleasing = false;
	bReleasePending = false;
	if (bPlayStartMontage)
	{
		bRecentPerfectGuard = false;
	}
	if (UTerPlayerCombatComponent* Combat = ActiveCombat.Get())
	{
		Combat->ClearStateWindows(TerCombatGameplayTags::State_GuardRecovery);
	}
	SetGuarding(true);
	if (bAllowPerfectGuardWindow)
	{
		OpenPerfectGuardWindow();
	}

	UAnimInstance* AnimInstance = GuardAnimInstance.Get();
	const UTerGuardMotionData* GuardMotion = ActiveGuardMotion;
	// Also on a resumed guard: a weapon stow notify in the end motion may already have put the weapon away.
	AActor* Avatar = GetAvatarActorFromActorInfo();
	UTerWeaponPresentationComponent* Presentation = Avatar ? Avatar->FindComponentByClass<UTerWeaponPresentationComponent>() : nullptr;
	if (Presentation && GuardMotion)
	{
		Presentation->SetWeaponPresentationStateWithAction(ActiveEquipmentSlot, ETerWeaponPresentationState::Action,
			GuardMotion->ActionSocketName, GuardMotion->ActionRelativeTransform, FGameplayTag());
	}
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
	UTerPlayerCombatComponent* Combat = ActiveCombat.Get();
	if (Combat && (Combat->GetActiveGuardReaction() == ETerCombatReaction::GuardHit
		|| Combat->GetActiveGuardReaction() == ETerCombatReaction::PerfectGuard))
	{
		// The guard reaction finishes first; HandleCombatReactionFinished releases afterwards.
		bReleasePending = true;
		return;
	}

	bReleasePending = false;
	if (Combat)
	{
		Combat->StopGuardReaction();
	}
	EndGuardPushback();
	SetGuarding(false);
	StopLightGuardHitMontage();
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
		if (bEnable && ActiveGuardMotion)
		{
			if (UTerPlayerAbilitySystemComponent* PlayerAbilitySystem = Cast<UTerPlayerAbilitySystemComponent>(AbilitySystem))
			{
				PlayerAbilitySystem->BeginGuardAttackBlock(ActiveGuardMotion->AttackBlockDurationAfterGuard);
			}
		}
		AbilitySystem->SetLooseGameplayTagCount(TerCombatGameplayTags::State_Guarding, bEnable ? 1 : 0);
	}
	if (const ATerCharacter* Character = Cast<ATerCharacter>(GetAvatarActorFromActorInfo()))
	{
		Character->GetTerCharacterMovement()->SetGuardMovement(bEnable);
	}
	if (!bEnable)
	{
		if (UTerPlayerCombatComponent* Combat = ActiveCombat.Get())
		{
			Combat->ClearStateWindows(TerCombatGameplayTags::State_PerfectGuard);
		}
	}
}

void UTerGameplayAbility_Guard::OpenPerfectGuardWindow()
{
	ClosePerfectGuardWindow();
	// No Perfect Guard through a heavy knockback (pushback or recovery), even when the key is mashed.
	if (HeavyKnockbackPhase != EHeavyKnockbackPhase::None)
	{
		return;
	}
	UTerPlayerCombatComponent* Combat = ActiveCombat.Get();
	const UTerPlayerAbilitySystemComponent* AbilitySystem = Cast<UTerPlayerAbilitySystemComponent>(
		GetAbilitySystemComponentFromActorInfo());
	UWorld* World = GetWorld();
	if (!bGuarding || !Combat || !ActiveGuardMotion || !AbilitySystem || !World
		|| AbilitySystem->GetLastGuardInputTime() < 0.0)
	{
		return;
	}

	const float DurationBonus = AbilitySystem->HasAttributeSetForAttribute(
		UTerPlayerAttributeSet::GetPerfectGuardDurationBonusAttribute())
		? AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetPerfectGuardDurationBonusAttribute()) : 0.0f;
	const double RemainingTime = FMath::Max(0.0f, ActiveGuardMotion->PerfectGuardDuration + DurationBonus)
		- (World->GetTimeSeconds() - AbilitySystem->GetLastGuardInputTime());
	if (RemainingTime <= 0.0)
	{
		return;
	}
	PerfectGuardWindowHandle = Combat->AddStateWindow(TerCombatGameplayTags::State_PerfectGuard);
	if (PerfectGuardWindowHandle.IsValid())
	{
		World->GetTimerManager().SetTimer(PerfectGuardTimer, this, &ThisClass::ClosePerfectGuardWindow,
			static_cast<float>(RemainingTime), false);
	}
}

void UTerGameplayAbility_Guard::ClosePerfectGuardWindow()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PerfectGuardTimer);
	}
	if (UTerPlayerCombatComponent* Combat = ActiveCombat.Get(); Combat && PerfectGuardWindowHandle.IsValid())
	{
		Combat->RemoveStateWindow(PerfectGuardWindowHandle);
	}
	PerfectGuardWindowHandle.Invalidate();
}

void UTerGameplayAbility_Guard::PreparePerfectGuardMontage()
{
	UTerPlayerCombatComponent* Combat = ActiveCombat.Get();
	if (!Combat || !ActiveGuardMotion)
	{
		return;
	}

	TArray<UAnimMontage*> Montages;
	for (UAnimMontage* Montage : ActiveGuardMotion->PerfectGuardMontages)
	{
		if (Montage)
		{
			Montages.AddUnique(Montage);
		}
	}
	const int32 Index = UTerUtilLibrary::RandomIndexExcluding(
		Montages.Num(), Montages.Find(LastPerfectGuardMontage.Get()));
	PreparedPerfectGuardMontage = Montages.IsValidIndex(Index) ? Montages[Index] : nullptr;
	Combat->SetReactionMontageOverride(ETerCombatReaction::PerfectGuard, PreparedPerfectGuardMontage.Get());
}

void UTerGameplayAbility_Guard::PrepareGuardHitMontage()
{
	UTerPlayerCombatComponent* Combat = ActiveCombat.Get();
	if (!Combat || !ActiveGuardMotion)
	{
		return;
	}

	TArray<UAnimMontage*> Montages;
	for (UAnimMontage* Montage : ActiveGuardMotion->GuardHitMontages)
	{
		if (Montage)
		{
			Montages.AddUnique(Montage);
		}
	}
	const int32 Index = FMath::RandHelper(Montages.Num());
	UAnimMontage* Montage = Montages.IsValidIndex(Index) ? Montages[Index] : nullptr;
	Combat->SetReactionMontageOverride(ETerCombatReaction::GuardHit, Montage);
}

void UTerGameplayAbility_Guard::PlayLightGuardHitMontage()
{
	UAnimInstance* AnimInstance = GuardAnimInstance.Get();
	if (!AnimInstance || !ActiveGuardMotion)
	{
		return;
	}
	TArray<UAnimMontage*> Montages;
	for (UAnimMontage* Montage : ActiveGuardMotion->LightGuardHitMontages)
	{
		if (Montage)
		{
			Montages.AddUnique(Montage);
		}
	}
	const int32 Index = UTerUtilLibrary::RandomIndexExcluding(Montages.Num(), Montages.Find(LastLightGuardHitMontage.Get()));
	UAnimMontage* Montage = Montages.IsValidIndex(Index) ? Montages[Index] : nullptr;
	if (Montage && AnimInstance->Montage_Play(Montage, 1.0f, EMontagePlayReturnType::MontageLength, 0.0f, false) > 0.0f)
	{
		if (FAnimMontageInstance* Instance = AnimInstance->GetActiveInstanceForMontage(Montage))
		{
			Instance->PushDisableRootMotion();
		}
		ActiveLightGuardHitMontage = Montage;
		LastLightGuardHitMontage = Montage;
	}
}

void UTerGameplayAbility_Guard::StopLightGuardHitMontage()
{
	UAnimInstance* AnimInstance = GuardAnimInstance.Get();
	UAnimMontage* Montage = ActiveLightGuardHitMontage.Get();
	ActiveLightGuardHitMontage.Reset();
	if (AnimInstance && Montage && AnimInstance->Montage_IsActive(Montage))
	{
		AnimInstance->Montage_Stop(Montage->BlendOut.GetBlendTime(), Montage);
	}
}

void UTerGameplayAbility_Guard::ApplyGuardImpact(const bool bPerfectGuard, const FVector& AttackDirection)
{
	UTerPlayerCombatComponent* Combat = ActiveCombat.Get();
	if (!Combat || !ActiveGuardMotion)
	{
		return;
	}

	const UTerGuardMotionData* GuardMotion = ActiveGuardMotion;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(HeavyGuardEndTimer);
	}
	if (!bPerfectGuard && GuardMotion->HeavyGuardHitMontage
		&& Combat->GetGuardImpactReactionStage() == TerCombatGameplayTags::Reaction_Falldown_GuardKnockback)
	{
		ApplyHeavyGuardImpact(AttackDirection);
		return;
	}
	StopHeavyGuardCameraEffect();
	const float Strength = FMath::Clamp(Combat->GetGuardImpactPoiseDamage()
		/ FMath::Max(GuardMotion->ImpactReferencePoiseDamage, 0.01f), 0.0f, 1.0f);
	const float MinPlayRate = FMath::Max(GuardMotion->MinGuardPlayRate, 0.01f);
	const float MaxPlayRate = FMath::Max(GuardMotion->MaxGuardPlayRate, MinPlayRate);
	Combat->SetGuardReactionPlayRate(FMath::Lerp(MaxPlayRate, MinPlayRate, Strength));

	const float Distance = FMath::Max(0.0f, GuardMotion->MaxGuardPushbackDistance) * Strength
		* (bPerfectGuard ? FMath::Clamp(GuardMotion->PerfectGuardPushbackMultiplier, 0.0f, 1.0f) : 1.0f);
	const float MaxDuration = FMath::Max(0.0f, GuardMotion->GuardPushbackDuration);
	const float MinDuration = FMath::Clamp(GuardMotion->MinGuardPushbackDuration, 0.0f, MaxDuration);
	const float Duration = FMath::Clamp(MaxDuration * Strength, MinDuration, MaxDuration);
	StartGuardPushback(AttackDirection, Distance, Duration, GuardMotion->GuardPushbackCurve);
}

void UTerGameplayAbility_Guard::ApplyHeavyGuardImpact(const FVector& AttackDirection)
{
	const UTerGuardMotionData* GuardMotion = ActiveGuardMotion;
	const float Duration = FMath::Max(0.0f, GuardMotion->HeavyGuardPushbackDuration);
	StartGuardPushback(AttackDirection, FMath::Max(0.0f, GuardMotion->HeavyGuardPushbackDistance), Duration,
		GuardMotion->HeavyGuardPushbackCurve);
	StartHeavyGuardDust();
	HeavyKnockbackPhase = EHeavyKnockbackPhase::Knockback;
	ClosePerfectGuardWindow();
	AActor* Avatar = GetAvatarActorFromActorInfo();
	// The weapon may be on the back (stowed by a previous knockback end) or still flying to the hand.
	if (UTerWeaponPresentationComponent* Presentation = Avatar ? Avatar->FindComponentByClass<UTerWeaponPresentationComponent>() : nullptr)
	{
		Presentation->SetWeaponPresentationStateWithAction(ActiveEquipmentSlot, ETerWeaponPresentationState::Action,
			GuardMotion->ActionSocketName, GuardMotion->ActionRelativeTransform, FGameplayTag());
	}
	if (GuardMotion->HeavyGuardScreenEffect.IsValid())
	{
		FTerScreenEffectRequest Request;
		Request.Target = Cast<APawn>(Avatar);
		Request.Instigator = Avatar;
		Request.EntryTag = GuardMotion->HeavyGuardScreenEffect;
		Request.PlaybackDuration = Duration;
		ActiveHeavyGuardScreenEffect = UTerScreenEffectFunctions::PlayScreenEffect(Request);
	}
	// The end section is reached even when the pushback could not start, so a looping hold never sticks.
	UWorld* World = GetWorld();
	if (World && Duration > UE_SMALL_NUMBER)
	{
		World->GetTimerManager().SetTimer(HeavyGuardEndTimer, this, &ThisClass::FinishHeavyGuardPushback, Duration, false);
	}
	else
	{
		FinishHeavyGuardPushback();
	}
}

void UTerGameplayAbility_Guard::StopHeavyGuardCameraEffect()
{
	UTerScreenEffectFunctions::StopScreenEffect(ActiveHeavyGuardScreenEffect);
	ActiveHeavyGuardScreenEffect = FTerScreenEffectHandle();
}

void UTerGameplayAbility_Guard::StartHeavyGuardDust()
{
	StopHeavyGuardDust();
	const UTerGuardMotionData* GuardMotion = ActiveGuardMotion;
	const AActor* Avatar = GetAvatarActorFromActorInfo();
	if (!GuardMotion || !Avatar || (!GuardMotion->HeavyGuardDustBurstEffect && !GuardMotion->HeavyGuardDustLoopEffect))
	{
		return;
	}
	// The loop follows the slide, so it only plays while the pushback root motion is running.
	const bool bSliding = GuardPushbackSourceID != static_cast<uint16>(ERootMotionSourceID::Invalid);
	for (const FName Socket : GuardMotion->HeavyGuardDustSockets)
	{
		USkeletalMeshComponent* Mesh = TerPresentationMesh::FindWithSocket(Avatar, Socket);
		if (!Mesh || Socket.IsNone() || !Mesh->DoesSocketExist(Socket))
		{
			continue;
		}
		if (GuardMotion->HeavyGuardDustBurstEffect)
		{
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, GuardMotion->HeavyGuardDustBurstEffect,
				Mesh->GetSocketLocation(Socket), Avatar->GetActorRotation());
		}
		if (GuardMotion->HeavyGuardDustLoopEffect && bSliding)
		{
			HeavyGuardDustComponents.Add(UNiagaraFunctionLibrary::SpawnSystemAttached(GuardMotion->HeavyGuardDustLoopEffect,
				Mesh, Socket, FVector::ZeroVector, FRotator::ZeroRotator, EAttachLocation::SnapToTarget, true));
		}
	}
}

void UTerGameplayAbility_Guard::StopHeavyGuardDust()
{
	for (const TWeakObjectPtr<UNiagaraComponent>& Component : HeavyGuardDustComponents)
	{
		if (UNiagaraComponent* Dust = Component.Get())
		{
			// Deactivate instead of destroy so live particles fade out; auto-destroy cleans up afterwards.
			Dust->Deactivate();
		}
	}
	HeavyGuardDustComponents.Reset();
}

void UTerGameplayAbility_Guard::FinishHeavyGuardPushback()
{
	UAnimInstance* AnimInstance = GuardAnimInstance.Get();
	UAnimMontage* Montage = ActiveGuardMotion ? ActiveGuardMotion->HeavyGuardHitMontage.Get() : nullptr;
	const FName EndSection = ActiveGuardMotion ? ActiveGuardMotion->HeavyGuardEndSectionName : NAME_None;
	if (AnimInstance && Montage && AnimInstance->Montage_IsActive(Montage) && Montage->IsValidSectionName(EndSection)
		&& AnimInstance->Montage_GetCurrentSection(Montage) != EndSection)
	{
		AnimInstance->Montage_JumpToSection(EndSection, Montage);
	}
}

void UTerGameplayAbility_Guard::StartGuardPushback(const FVector& AttackDirection, const float Distance,
	const float Duration, UCurveFloat* Curve)
{
	EndGuardPushback();
	ATerCharacter* Character = Cast<ATerCharacter>(GetAvatarActorFromActorInfo());
	UAnimInstance* AnimInstance = GuardAnimInstance.Get();
	const FVector Direction = AttackDirection.GetSafeNormal2D();
	UTerCharacterMovementComponent* Movement = Character ? Character->GetTerCharacterMovement() : nullptr;
	if (!Movement || !AnimInstance || Direction.IsNearlyZero() || Distance <= UE_SMALL_NUMBER
		|| Duration <= UE_SMALL_NUMBER)
	{
		return;
	}

	TSharedPtr<FRootMotionSource_MoveToDynamicForce> Pushback = MakeShared<FRootMotionSource_MoveToDynamicForce>();
	Pushback->InstanceName = FName(TEXT("GuardPushback"));
	Pushback->AccumulateMode = ERootMotionAccumulateMode::Override;
	Pushback->Priority = 900;
	// Horizontal only: the floor keeps Z, so small dips no longer read as liftoff (which cancels the guard).
	Pushback->Settings.SetFlag(ERootMotionSourceSettingsFlags::IgnoreZAccumulate);
	Pushback->StartLocation = Character->GetActorLocation();
	Pushback->InitialTargetLocation = Pushback->StartLocation + Direction * Distance;
	Pushback->TargetLocation = Pushback->InitialTargetLocation;
	Pushback->Duration = Duration;
	Pushback->bRestrictSpeedToExpected = true;
	Pushback->TimeMappingCurve = Curve;
	Pushback->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::ClampVelocity;
	Pushback->FinishVelocityParams.ClampVelocity = 0.0f;
	GuardPushbackSourceID = Movement->ApplyRootMotionSource(Pushback);
	if (GuardPushbackSourceID == static_cast<uint16>(ERootMotionSourceID::Invalid))
	{
		return;
	}
	GuardPushbackMovement = Movement;
	if (UTerPlayerCombatComponent* Combat = ActiveCombat.Get())
	{
		Combat->SetRootMotionSuppressed(ETerPlayerRootMotionSuppression::GuardPushback, true);
	}
	GetWorld()->GetTimerManager().SetTimer(GuardPushbackTimer, this, &ThisClass::EndGuardPushback, Duration, false);
}

void UTerGameplayAbility_Guard::EndGuardPushback()
{
	StopHeavyGuardDust();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(GuardPushbackTimer);
	}
	if (GuardPushbackSourceID == static_cast<uint16>(ERootMotionSourceID::Invalid))
	{
		return;
	}

	if (UTerCharacterMovementComponent* Movement = GuardPushbackMovement.Get())
	{
		Movement->RemoveRootMotionSourceByID(GuardPushbackSourceID);
	}
	GuardPushbackSourceID = static_cast<uint16>(ERootMotionSourceID::Invalid);
	GuardPushbackMovement.Reset();
	if (UTerPlayerCombatComponent* Combat = ActiveCombat.Get())
	{
		Combat->SetRootMotionSuppressed(ETerPlayerRootMotionSuppression::GuardPushback, false);
	}
}

void UTerGameplayAbility_Guard::HandleCombatReaction(const FTerCombatReactionResult Result, const FVector AttackDirection)
{
	const ETerCombatReaction Reaction = Result.Reaction;
	const UTerPlayerCombatComponent* ReactionCombat = ActiveCombat.Get();
	const bool bAfterimageGuard = ReactionCombat && ReactionCombat->IsAfterimagePerfectGuard();
	const bool bLightGuard = ReactionCombat && !ReactionCombat->IsAbsorbingGuardReaction() && ReactionCombat->IsLightGuardReaction();
	StopLightGuardHitMontage();
	bPerfectGuardRideCancel = Reaction == ETerCombatReaction::PerfectGuard;
	if (Reaction == ETerCombatReaction::PerfectGuard)
	{
		bRecentPerfectGuard = true;
		// The combat component starts the prepared montage before broadcasting this reaction.
		if (UAnimInstance* AnimInstance = GuardAnimInstance.Get(); AnimInstance && PreparedPerfectGuardMontage.IsValid()
			&& AnimInstance->Montage_IsActive(PreparedPerfectGuardMontage.Get()))
		{
			LastPerfectGuardMontage = PreparedPerfectGuardMontage;
		}
		PreparePerfectGuardMontage();
	}
	else if (Reaction == ETerCombatReaction::GuardHit)
	{
		PrepareGuardHitMontage();
	}
	if (Reaction != ETerCombatReaction::GuardHit && Reaction != ETerCombatReaction::PerfectGuard)
	{
		return;
	}
	// An absorbed hit keeps the heavy guard's pushback, camera and dust; only the guard feedback below plays.
	if (bLightGuard)
	{
		EndGuardPushback();
		PlayLightGuardHitMontage();
	}
	if (bAfterimageGuard)
	{
		EndGuardPushback();
		const ATerCharacter* Character = Cast<ATerCharacter>(GetAvatarActorFromActorInfo());
		UTerPlayerAfterimageComponent* Afterimages = Character ? Character->GetAfterimageComponent() : nullptr;
		if (Afterimages && ActiveGuardMotion)
		{
			const int32 PreviousIndex = LastAfterimageGuardMotion.Get() == ActiveGuardMotion.Get()
				? LastAfterimagePoseIndex : INDEX_NONE;
			const int32 Index = UTerUtilLibrary::RandomIndexExcluding(ActiveGuardMotion->AfterimagePoses.Num(), PreviousIndex);
			const FTerGuardAfterimagePose& Pose = ActiveGuardMotion->AfterimagePoses[Index];
			const FTerAfterimageSettings Settings = ActiveGuardMotion->PerfectGuardAfterimagePreset
				? ActiveGuardMotion->PerfectGuardAfterimagePreset->Settings : Afterimages->GetDefaultSettings();
			if (Afterimages->CaptureMontageAfterimage(Pose.Montage, FMath::FRandRange(Pose.StartTime, Pose.EndTime), Settings))
			{
				LastAfterimageGuardMotion = ActiveGuardMotion.Get();
				LastAfterimagePoseIndex = Index;
			}
		}
	}
	else if (!bLightGuard && (!ReactionCombat || !ReactionCombat->IsAbsorbingGuardReaction()))
	{
		ApplyGuardImpact(Reaction == ETerCombatReaction::PerfectGuard, AttackDirection);
	}

	AActor* Avatar = GetAvatarActorFromActorInfo();
	const ATerCharacter* Character = Cast<ATerCharacter>(Avatar);
	if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(this); Sound && Character)
	{
		FGameplayTag SoundTag = Reaction == ETerCombatReaction::PerfectGuard
			? TerSoundTags::Player_PerfectGuard : TerSoundTags::Player_GuardHit;
		if (Reaction == ETerCombatReaction::GuardHit && ReactionCombat && !ReactionCombat->IsAbsorbingGuardReaction()
			&& ActiveGuardMotion && ActiveGuardMotion->HeavyGuardHitMontage
			&& ReactionCombat->GetGuardImpactReactionStage() == TerCombatGameplayTags::Reaction_Falldown_GuardKnockback)
		{
			SoundTag = TerSoundTags::Player_GuardKnockback;
		}
		Sound->PlayAtLocation(SoundTag, Character->GetActorLocation(), Avatar);
	}
	const UTerWeaponPresentationComponent* Presentation = Avatar
		? Avatar->FindComponentByClass<UTerWeaponPresentationComponent>()
		: nullptr;
	const ATerPresentationActor* Weapon = Presentation ? Presentation->GetPresentedActor(ActiveEquipmentSlot) : nullptr;
	UTerGuardEffectComponent* GuardEffect = Weapon ? Weapon->FindComponentByClass<UTerGuardEffectComponent>() : nullptr;
	if (GuardEffect)
	{
		const bool bLightAttack = ReactionCombat && ReactionCombat->GetGuardImpactReactionStage() == TerCombatGameplayTags::Reaction_Light;
		GuardEffect->PlayGuardEffect(ActiveGuardMotion, Reaction == ETerCombatReaction::PerfectGuard, Avatar->GetActorRotation(), bLightAttack);
	}
}

void UTerGameplayAbility_Guard::HandleCombatReactionFinished(const FTerCombatReactionResult Result)
{
	const ETerCombatReaction Reaction = Result.Reaction;
	if (Reaction == ETerCombatReaction::GuardHit)
	{
		StopHeavyGuardCameraEffect();
		if (HeavyKnockbackPhase == EHeavyKnockbackPhase::Knockback)
		{
			BeginHeavyKnockbackRecovery();
			return;
		}
	}
	if (bReleasePending && (Reaction == ETerCombatReaction::GuardHit
		|| Reaction == ETerCombatReaction::PerfectGuard))
	{
		ReleaseGuard();
	}
}

void UTerGameplayAbility_Guard::BeginHeavyKnockbackRecovery()
{
	// The guard ends here regardless of input; this gap is intended (the player can already move).
	HeavyKnockbackPhase = EHeavyKnockbackPhase::Recovery;
	bReleasePending = false;
	ClosePerfectGuardWindow();
	SetGuarding(false);

	const UTerPlayerCombatComponent* Combat = ActiveCombat.Get();
	UAnimInstance* AnimInstance = GuardAnimInstance.Get();
	UAnimMontage* Montage = Combat ? Combat->GetActiveCanMoveReactionMontage() : nullptr;
	if (AnimInstance && Montage)
	{
		FOnMontageBlendingOutStarted BlendingOutDelegate;
		BlendingOutDelegate.BindUObject(this, &ThisClass::HandleHeavyGuardMontageBlendingOut);
		AnimInstance->Montage_SetBlendingOutDelegate(BlendingOutDelegate, Montage);
		FOnMontageEnded EndDelegate;
		EndDelegate.BindUObject(this, &ThisClass::HandleHeavyGuardMontageEnded);
		AnimInstance->Montage_SetEndDelegate(EndDelegate, Montage);
		return;
	}
	// No CanMove notify: the reaction finished with the montage itself.
	FinishHeavyKnockbackRecovery();
}

void UTerGameplayAbility_Guard::HandleHeavyGuardMontageBlendingOut(UAnimMontage* Montage, const bool bInterrupted)
{
	// Held guard: resume as the end motion finishes (or is cut by movement), so it blends straight into the
	// AnimBP guard pose instead of passing through idle and the guard start motion.
	const UTerPlayerAbilitySystemComponent* AbilitySystem = Cast<UTerPlayerAbilitySystemComponent>(
		GetAbilitySystemComponentFromActorInfo());
	if (HeavyKnockbackPhase == EHeavyKnockbackPhase::Recovery && ActiveGuardMotion
		&& Montage == ActiveGuardMotion->HeavyGuardHitMontage && AbilitySystem && AbilitySystem->IsGuardInputHeld())
	{
		HeavyKnockbackPhase = EHeavyKnockbackPhase::None;
		// Recovery re-entry is a plain guard: no Perfect Guard even when the key was re-pressed during recovery.
		EnterGuard(/*bPlayStartMontage*/ false, /*bAllowPerfectGuardWindow*/ false);
	}
}

void UTerGameplayAbility_Guard::HandleHeavyGuardMontageEnded(UAnimMontage* Montage, const bool bInterrupted)
{
	// Interrupted by movement counts too: a held guard key still re-enters the guard.
	if (HeavyKnockbackPhase == EHeavyKnockbackPhase::Recovery && ActiveGuardMotion
		&& Montage == ActiveGuardMotion->HeavyGuardHitMontage)
	{
		FinishHeavyKnockbackRecovery();
	}
}

void UTerGameplayAbility_Guard::FinishHeavyKnockbackRecovery()
{
	HeavyKnockbackPhase = EHeavyKnockbackPhase::None;
	const UTerPlayerAbilitySystemComponent* AbilitySystem = Cast<UTerPlayerAbilitySystemComponent>(
		GetAbilitySystemComponentFromActorInfo());
	if (AbilitySystem && AbilitySystem->IsGuardInputHeld())
	{
		// A fresh guard entry (start motion, weapon draw) without a Perfect Guard window, as above.
		EnterGuard(/*bPlayStartMontage*/ true, /*bAllowPerfectGuardWindow*/ false);
		return;
	}
	bReleasing = true;
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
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
