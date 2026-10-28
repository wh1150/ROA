#include "TerGameplayAbility_Guard.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Character/TerCharacter.h"
#include "Combat/Component/TerGuardEffectComponent.h"
#include "Combat/TerCombatGameplayTags.h"
#include "Engine/World.h"
#include "GameFramework/RootMotionSource.h"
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
	GuardAnimInstance = AnimInstance;
	ActiveGuardMotion = GuardMotion;
	ActiveEquipmentSlot = EquipmentSlot;
	// Guard reactions play this weapon's motions; monsters keep their component montages.
	PreparePerfectGuardMontage();
	PrepareGuardHitMontage();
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
	SetGuarding(false);
	if (UTerPlayerCombatComponent* Combat = ActiveCombat.Get())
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
		: nullptr; Presentation && ActiveEquipmentSlot.IsValid())
	{
		// Guard break cancels this ability before OnReactionRequested is broadcast.
		// Spawn at the guarding weapon before it transitions back to its stowed socket.
		if (bWasCancelled && ActiveCombat.IsValid()
			&& ActiveCombat->GetActiveReaction() == ETerCombatReaction::GuardBroken)
		{
			const ATerPresentationActor* Weapon = Presentation->GetPresentedActor(ActiveEquipmentSlot);
			if (UTerGuardEffectComponent* GuardEffect = Weapon ? Weapon->FindComponentByClass<UTerGuardEffectComponent>() : nullptr)
			{
				GuardEffect->PlayGuardBreakEffect(Avatar->GetActorRotation());
			}
		}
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
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UTerGameplayAbility_Guard::InputPressed(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo)
{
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

	//const bool bResume = !bRecentPerfectGuard && AbilitySystem &&
	//	AbilitySystem->HasMatchingGameplayTag(TerCombatGameplayTags::State_GuardRecovery);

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

void UTerGameplayAbility_Guard::EnterGuard(const bool bPlayStartMontage)
{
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
	OpenPerfectGuardWindow();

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

void UTerGameplayAbility_Guard::ApplyGuardImpact(const bool bPerfectGuard, const FVector& AttackDirection)
{
	UTerPlayerCombatComponent* Combat = ActiveCombat.Get();
	if (!Combat || !ActiveGuardMotion)
	{
		return;
	}

	const UTerGuardMotionData* GuardMotion = ActiveGuardMotion;
	const float Strength = FMath::Clamp(Combat->GetGuardImpactPoiseDamage()
		/ FMath::Max(GuardMotion->ImpactReferencePoiseDamage, 0.01f), 0.0f, 1.0f);
	const float MinPlayRate = FMath::Max(GuardMotion->MinGuardPlayRate, 0.01f);
	const float MaxPlayRate = FMath::Max(GuardMotion->MaxGuardPlayRate, MinPlayRate);
	Combat->SetGuardReactionPlayRate(FMath::Lerp(MaxPlayRate, MinPlayRate, Strength));

	EndGuardPushback();
	ATerCharacter* Character = Cast<ATerCharacter>(GetAvatarActorFromActorInfo());
	UAnimInstance* AnimInstance = GuardAnimInstance.Get();
	const FVector Direction = AttackDirection.GetSafeNormal2D();
	const float Distance = FMath::Max(0.0f, GuardMotion->MaxGuardPushbackDistance) * Strength
		* (bPerfectGuard ? FMath::Clamp(GuardMotion->PerfectGuardPushbackMultiplier, 0.0f, 1.0f) : 1.0f);
	const float MaxDuration = FMath::Max(0.0f, GuardMotion->GuardPushbackDuration);
	const float MinDuration = FMath::Clamp(GuardMotion->MinGuardPushbackDuration, 0.0f, MaxDuration);
	const float Duration = FMath::Clamp(MaxDuration * Strength, MinDuration, MaxDuration);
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
	Pushback->Settings.SetFlag(ERootMotionSourceSettingsFlags::UseSensitiveLiftoffCheck);
	Pushback->StartLocation = Character->GetActorLocation();
	Pushback->InitialTargetLocation = Pushback->StartLocation + Direction * Distance;
	Pushback->TargetLocation = Pushback->InitialTargetLocation;
	Pushback->Duration = Duration;
	Pushback->bRestrictSpeedToExpected = true;
	Pushback->TimeMappingCurve = GuardMotion->GuardPushbackCurve;
	Pushback->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::ClampVelocity;
	Pushback->FinishVelocityParams.ClampVelocity = 0.0f;
	GuardPushbackSourceID = Movement->ApplyRootMotionSource(Pushback);
	if (GuardPushbackSourceID == static_cast<uint16>(ERootMotionSourceID::Invalid))
	{
		return;
	}
	GuardPushbackMovement = Movement;
	PreviousPushbackRootMotionMode = AnimInstance->RootMotionMode;
	AnimInstance->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
	GetWorld()->GetTimerManager().SetTimer(GuardPushbackTimer, this, &ThisClass::EndGuardPushback, Duration, false);
}

void UTerGameplayAbility_Guard::EndGuardPushback()
{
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
	if (UAnimInstance* AnimInstance = GuardAnimInstance.Get())
	{
		AnimInstance->SetRootMotionMode(PreviousPushbackRootMotionMode);
	}
}

void UTerGameplayAbility_Guard::HandleCombatReaction(const FTerCombatReactionResult Result, const FVector AttackDirection)
{
	const ETerCombatReaction Reaction = Result.Reaction;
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
	ApplyGuardImpact(Reaction == ETerCombatReaction::PerfectGuard, AttackDirection);

	AActor* Avatar = GetAvatarActorFromActorInfo();
	const ATerCharacter* Character = Cast<ATerCharacter>(Avatar);
	if (UTerSoundSubsystem* Sound = UTerSoundSubsystem::Get(this); Sound && Character)
	{
		Sound->PlayAtLocation(Reaction == ETerCombatReaction::PerfectGuard
			? TerSoundTags::Player_PerfectGuard : TerSoundTags::Player_GuardHit, Character->GetActorLocation(), Avatar);
	}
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

void UTerGameplayAbility_Guard::HandleCombatReactionFinished(const FTerCombatReactionResult Result)
{
	const ETerCombatReaction Reaction = Result.Reaction;
	if (bReleasePending && (Reaction == ETerCombatReaction::GuardHit
		|| Reaction == ETerCombatReaction::PerfectGuard))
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
