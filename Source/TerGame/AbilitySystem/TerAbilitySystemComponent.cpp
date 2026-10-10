// Copyright Epic Games, Inc. All Rights Reserved.

#include "AbilitySystem/TerAbilitySystemComponent.h"

#include "GameFramework/Actor.h"
#include "Player/Combat/Abilities/TerGameplayAbility_Attack.h"
#include "Player/Combat/Combo/TerComboComponent.h"
#include "Player/Combat/Combo/TerChargeComboComponent.h"

#if !UE_BUILD_SHIPPING
#include "Character/TerCharacter.h"
#include "Player/Abilities/TerGameplayAbility_Dash.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#include "Player/Component/TerPlayerDebugComponent.h"
#include "Player/TerPlayerTags.h"
#endif

void UTerAbilitySystemComponent::AbilityInputTagPressed(const FGameplayTag& InputTag)
{
	ABILITYLIST_SCOPE_LOCK();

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

void UTerAbilitySystemComponent::AbilityInputTagReleased(const FGameplayTag& InputTag)
{
	ABILITYLIST_SCOPE_LOCK();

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

FGameplayAbilitySpec* UTerAbilitySystemComponent::FindAbilitySpecForInputTag(const FGameplayTag& InputTag)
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

FPredictionKey UTerAbilitySystemComponent::GetActivationPredictionKey(const FGameplayAbilitySpec& Spec) const
{
	const TArray<UGameplayAbility*> Instances = Spec.GetAbilityInstances();
	return Instances.IsEmpty() ? FPredictionKey() : Instances.Last()->GetCurrentActivationInfo().GetActivationPredictionKey();
}
