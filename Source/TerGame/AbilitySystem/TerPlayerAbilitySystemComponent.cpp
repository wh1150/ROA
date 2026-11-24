// Copyright Epic Games, Inc. All Rights Reserved.

#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "AbilitySystem/TerGameplayAbility.h"

#include "Character/TerCharacter.h"
#include "Combat/Component/TerCombatComponent.h"
#include "Combat/Component/TerPlayerCombatComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Player/Abilities/TerGameplayAbility_Dash.h"
#include "Player/Abilities/TerGameplayAbility_RideDrone.h"
#include "Player/Combat/Abilities/TerGameplayAbility_Attack.h"
#include "Player/Combat/Abilities/TerGameplayAbility_Guard.h"
#include "Player/Component/TerInteractionComponent.h"
#include "Player/Combat/Combo/TerComboComponent.h"
#include "Player/Combat/Combo/TerChargeComboComponent.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#include "Player/TerPlayerTags.h"
#include "TimerManager.h"

#if !UE_BUILD_SHIPPING
#include "Player/Component/TerPlayerDebugComponent.h"
#endif

UTerPlayerAbilitySystemComponent::UTerPlayerAbilitySystemComponent()
{
	AbilityActivatedCallbacks.AddUObject(this, &ThisClass::HandlePlayerAbilityActivated);
	OnAbilityEnded.AddUObject(this, &ThisClass::HandlePlayerAbilityEnded);
}

void UTerPlayerAbilitySystemComponent::HandlePlayerAbilityActivated(UGameplayAbility* Ability)
{
	if (Ability && Ability->IsA<UTerGameplayAbility_Dash>())
	{
		PendingDashAttack = FGameplayAbilitySpecHandle();
	}
	if (UTerGameplayAbility* TerAbility = Cast<UTerGameplayAbility>(Ability)) TerAbility->NotifyPlayerAbilityActivated(this);
}

void UTerPlayerAbilitySystemComponent::HandlePlayerAbilityEnded(const FAbilityEndedData& Data)
{
	if (UTerGameplayAbility* TerAbility = Cast<UTerGameplayAbility>(Data.AbilityThatEnded)) TerAbility->NotifyPlayerAbilityEnded(this, Data.bWasCancelled);
}

bool UTerPlayerAbilitySystemComponent::TryRideFromPerfectGuard()
{
	if (!HasMatchingGameplayTag(TerPlayerTags::State_Action_Guard)) return false;
	ATerCharacter* Character = Cast<ATerCharacter>(GetAvatarActor());
	const UTerInteractionComponent* Interaction = Character ? Character->GetInteractionComponent() : nullptr;
	const FTerInteractionOption* Option = Interaction ? Interaction->GetSelectedOption() : nullptr;
	AActor* Target = Option ? Option->Target.Get() : nullptr;
	const ITerRideable* Rideable = Cast<ITerRideable>(Target);
	if (!Rideable || Option->Action || !Rideable->CanBeRidden(Character) || !Interaction->IsCurrentOptionValid(*Option)) return false;
	for (const FGameplayAbilitySpec& Spec : GetActivatableAbilities())
	{
		const UTerGameplayAbility_Guard* Guard = Spec.IsActive() ? Cast<UTerGameplayAbility_Guard>(Spec.GetPrimaryInstance()) : nullptr;
		if (!Guard || !Guard->CanCancelIntoRide()) continue;
		// 가드 자체의 정리 경로가 반응 몽타주·밀림·GuardStun을 해제한 뒤 탑승을 시작한다.
		CancelAbilityHandle(Spec.Handle);
		if (UTerPlayerCombatComponent* Combat = Character->GetPlayerCombatComponent()) Combat->StopCanMoveReactionMontage();
		UTerGameplayAbility_RideDrone::Start(Character, Target);
		return true;
	}
	return false;
}

void UTerPlayerAbilitySystemComponent::AbilityInputTagPressed(const FGameplayTag& InputTag)
{
	ABILITYLIST_SCOPE_LOCK();
	// Interactions consume action input without buffering attacks or held guard.
	if (HasMatchingGameplayTag(TerPlayerTags::State_Action_Interact)
		|| HasMatchingGameplayTag(TerPlayerTags::State_Action_Rest)
		|| HasMatchingGameplayTag(TerPlayerTags::State_Action_Portal)
		|| HasMatchingGameplayTag(TerPlayerTags::State_Action_Execution))
	{
		return;
	}

	const bool bWasGrabbed = HasMatchingGameplayTag(TerPlayerTags::State_Grabbed);
	OnInputTagPressed.Broadcast(InputTag);
	// The press that escapes a grab must not also activate a normal action in this call.
	if (bWasGrabbed) { return; }
	if (InputTag == TerPlayerTags::Input_Interact && TryRideFromPerfectGuard()) return;

	// 드론에 올라탄 동안 공격 입력(좌클릭)은 일반 공격이 아니라 드론 던지기다.
	if (InputTag == TerPlayerTags::Input_Katana && HasMatchingGameplayTag(TerPlayerTags::State_Action_Ride))
	{
		UTerGameplayAbility_RideDrone::RequestThrow(this);
		return;
	}

	if (InputTag == TerPlayerTags::Input_Guard)
	{
		bGuardInputHeld = true;
		++GuardInputSerial;
		if (const UWorld* World = GetWorld())
		{
			LastGuardInputTime = World->GetTimeSeconds();
		}
	}

#if !UE_BUILD_SHIPPING
	AActor* DebugAvatar = GetAvatarActor();
	UTerPlayerDebugComponent* Debug = DebugAvatar ? DebugAvatar->FindComponentByClass<UTerPlayerDebugComponent>() : nullptr;
	if (Debug)
	{
		Debug->RecordInput(InputTag, TEXT("Pressed"));
	}
#endif
	FGameplayAbilitySpec* Spec = FindAbilitySpecForInputTag(InputTag);
	if (!Spec)
	{
#if !UE_BUILD_SHIPPING
		if (Debug)
		{
			Debug->RecordInput(InputTag, TEXT("Rejected: no matching ability"));
		}
#endif
		return;
	}

	Spec->InputPressed = true;
	if (Spec->Ability && Spec->Ability->IsA<UTerGameplayAbility_Attack>())
	{
		AActor* Avatar = GetAvatarActor();
		UTerComboComponent* Combo = UTerComboComponent::FindActiveCombo(Avatar);
		if (InputTag == TerPlayerTags::Input_Katana && HasMatchingGameplayTag(TerPlayerTags::State_Action_Dash))
		{
			constexpr float DashAttackBufferTime = 0.2f;
			const ATerCharacter* Character = Cast<ATerCharacter>(Avatar);
			const UTerCharacterMovementComponent* Movement = Character ? Character->GetTerCharacterMovement() : nullptr;
			if (Movement && Movement->IsDashing() &&
				Movement->GetDashDuration() * (1.0f - Movement->GetDashProgress()) <= DashAttackBufferTime)
			{
				PendingDashAttack = Spec->Handle;
			}
			return;
		}
		if (const UTerChargeComboComponent* ChargeCombo = Cast<UTerChargeComboComponent>(Combo);
			ChargeCombo && ChargeCombo->IsChargeActive())
		{
			return;
		}
		if (Combo && Combo->IsAttacking())
		{
#if !UE_BUILD_SHIPPING
			if (Debug)
			{
				Debug->RecordInput(InputTag, Combo->IsInputBufferOpen()
					? TEXT("Accepted: next attack queued") : TEXT("Rejected: input buffer closed"));
			}
#endif
			Combo->QueueAttack(Spec->Handle);
			return;
		}
	}
	if (Spec->IsActive())
	{
#if !UE_BUILD_SHIPPING
		if (Debug)
		{
			Debug->RecordInput(InputTag, TEXT("Forwarded to active ability; no new activation"));
		}
#endif
		AbilitySpecInputPressed(*Spec);

		// Lets WaitInputPress tasks in the active ability observe the press.
		InvokeReplicatedEvent(EAbilityGenericReplicatedEvent::InputPressed, Spec->Handle, GetActivationPredictionKey(*Spec));
	}
	else
	{
#if !UE_BUILD_SHIPPING
		const bool bActivated = TryActivateAbility(Spec->Handle);
		if (Debug)
		{
			FString Result = bActivated ? TEXT("Accepted: ability activated") : TEXT("Rejected: activation conditions failed");
			if (bActivated && !Spec->IsActive() &&
				(Spec->Ability->IsA<UTerGameplayAbility_Attack>() || Spec->Ability->IsA<UTerGameplayAbility_Dash>()))
			{
				Result = TEXT("Ended during activation; see events");
			}
			else if (!bActivated && Spec->Ability->IsA<UTerGameplayAbility_Attack>() &&
				HasMatchingGameplayTag(TerPlayerTags::State_Action_Dash))
			{
				Result = TEXT("Rejected: dashing");
			}
			else if (!bActivated && Spec->Ability->IsA<UTerGameplayAbility_Dash>())
			{
				const ATerCharacter* Character = Cast<ATerCharacter>(DebugAvatar);
				const UTerCharacterMovementComponent* Movement = Character ? Character->GetTerCharacterMovement() : nullptr;
				const UTerComboComponent* Combo = Character ? Character->GetComboComponent() : nullptr;
				if (Movement && Movement->IsDashing())
				{
					Result = TEXT("Rejected: already dashing");
				}
				else if (Movement && !Movement->IsMovingOnGround())
				{
					Result = TEXT("Rejected: dash requires ground");
				}
				else if (Combo && !Combo->CanDash())
				{
					Result = TEXT("Rejected: dash window closed");
				}
			}
			Debug->RecordInput(InputTag, Result);
		}
#else
		TryActivateAbility(Spec->Handle);
#endif
	}
}

void UTerPlayerAbilitySystemComponent::AbilityInputTagReleased(const FGameplayTag& InputTag)
{
	ABILITYLIST_SCOPE_LOCK();

	if (InputTag == TerPlayerTags::Input_Guard)
	{
		bGuardInputHeld = false;
		LastGuardInputTime = -1.0;
	}

#if !UE_BUILD_SHIPPING
	AActor* Avatar = GetAvatarActor();
	if (UTerPlayerDebugComponent* Debug = Avatar ? Avatar->FindComponentByClass<UTerPlayerDebugComponent>() : nullptr)
	{
		Debug->RecordEvent(FString::Printf(TEXT("Input %s released"), *InputTag.ToString()));
	}
#endif
	FGameplayAbilitySpec* Spec = FindAbilitySpecForInputTag(InputTag);
	if (!Spec)
	{
		return;
	}

	Spec->InputPressed = false;
	if (Spec->IsActive())
	{
		AbilitySpecInputReleased(*Spec);

		// Lets WaitInputRelease tasks in the active ability observe the release.
		InvokeReplicatedEvent(EAbilityGenericReplicatedEvent::InputReleased, Spec->Handle, GetActivationPredictionKey(*Spec));
	}
}

void UTerPlayerAbilitySystemComponent::NotifyAbilityEnded(FGameplayAbilitySpecHandle Handle, UGameplayAbility* Ability,
	bool bWasCancelled)
{
	if (Ability && Ability->IsA<UTerGameplayAbility_Dash>() && bWasCancelled)
	{
		PendingDashAttack = FGameplayAbilitySpecHandle();
	}
	const bool bEvaluate = Ability &&
		(Ability->IsA<UTerGameplayAbility_Attack>() || Ability->IsA<UTerGameplayAbility_Dash>());
	Super::NotifyAbilityEnded(Handle, Ability, bWasCancelled);
	if (bEvaluate)
	{
		RequestActionEvaluation();
	}
}

void UTerPlayerAbilitySystemComponent::RequestActionEvaluation()
{
	if (UWorld* World = GetWorld(); World && (bGuardInputHeld || PendingDashAttack.IsValid()) && !ActionEvaluationTimer.IsValid())
	{
		// Attack cleanup may hand off to another combo ability before this callback runs.
		ActionEvaluationTimer = World->GetTimerManager().SetTimerForNextTick(this, &ThisClass::EvaluateNextAction);
	}
}

void UTerPlayerAbilitySystemComponent::EvaluateNextAction()
{
	ActionEvaluationTimer.Invalidate();
	const ATerCharacter* Character = Cast<ATerCharacter>(GetAvatarActor());
	if (!Character || !Character->IsLocallyControlled())
	{
		PendingDashAttack = FGameplayAbilitySpecHandle();
		return;
	}
	const UTerCharacterMovementComponent* Movement = Character->GetTerCharacterMovement();
	if (Movement && Movement->IsDashing())
	{
		return;
	}
	const FGameplayAbilitySpecHandle DashAttack = PendingDashAttack;
	PendingDashAttack = FGameplayAbilitySpecHandle();
	const UTerComboComponent* Combo = Character->GetComboComponent();
	const UTerCombatComponent* Combat = Character->GetCombatComponent();
	if (!Movement || !Movement->IsMovingOnGround() ||
		!Combo || Combo->GetActionState().IsValid() || (Combat && Combat->IsReacting()))
	{
		return;
	}

	ABILITYLIST_SCOPE_LOCK();
	if (DashAttack.IsValid() && Movement->CanDashAttack())
	{
		if (FGameplayAbilitySpec* Spec = FindAbilitySpecFromHandle(DashAttack);
			Spec && !Spec->IsActive() && TryActivateAbility(DashAttack))
		{
			return;
		}
	}
	if (!bGuardInputHeld)
	{
		return;
	}
	if (FGameplayAbilitySpec* Spec = FindAbilitySpecForInputTag(TerPlayerTags::Input_Guard);
		Spec && !Spec->IsActive())
	{
		Spec->InputPressed = true;
		TryActivateAbility(Spec->Handle);
	}
}

void UTerPlayerAbilitySystemComponent::ResetActionInput()
{
	PendingDashAttack = FGameplayAbilitySpecHandle();
	bGuardInputHeld = false;
	LastGuardInputTime = -1.0;
	GuardAttackBlockedUntil = 0.0;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ActionEvaluationTimer);
	}
	ActionEvaluationTimer.Invalidate();
}

void UTerPlayerAbilitySystemComponent::BeginGuardAttackBlock(float Duration)
{
	if (const UWorld* World = GetWorld())
	{
		GuardAttackBlockedUntil = World->GetTimeSeconds() + FMath::Max(0.0f, Duration);
	}
}

bool UTerPlayerAbilitySystemComponent::IsGuardAttackBlocked() const
{
	const UWorld* World = GetWorld();
	return World && World->GetTimeSeconds() < GuardAttackBlockedUntil;
}

FGameplayAbilitySpec* UTerPlayerAbilitySystemComponent::FindAbilitySpecForInputTag(const FGameplayTag& InputTag)
{
	if (!InputTag.IsValid())
	{
		return nullptr;
	}

	// Only the first matching spec handles the input, even if its activation fails.
	for (FGameplayAbilitySpec& Spec : ActivatableAbilities.Items)
	{
		if (Spec.Ability && Spec.GetDynamicSpecSourceTags().HasTagExact(InputTag))
		{
			return &Spec;
		}
	}

	return nullptr;
}

FPredictionKey UTerPlayerAbilitySystemComponent::GetActivationPredictionKey(const FGameplayAbilitySpec& Spec) const
{
	const TArray<UGameplayAbility*> Instances = Spec.GetAbilityInstances();
	return Instances.IsEmpty() ? FPredictionKey() : Instances.Last()->GetCurrentActivationInfo().GetActivationPredictionKey();
}
