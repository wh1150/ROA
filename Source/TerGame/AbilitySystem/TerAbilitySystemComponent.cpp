// Copyright Epic Games, Inc. All Rights Reserved.

#include "AbilitySystem/TerAbilitySystemComponent.h"

#include "GameFramework/Actor.h"
#include "Player/Combat/Abilities/TerGameplayAbility_Attack.h"
#include "Player/Combat/Combo/TerComboComponent.h"

void UTerAbilitySystemComponent::AbilityInputTagPressed(const FGameplayTag& InputTag)
{
	ABILITYLIST_SCOPE_LOCK();

	FGameplayAbilitySpec* Spec = FindAbilitySpecForInputTag(InputTag);
	if (!Spec)
	{
		return;
	}

	Spec->InputPressed = true;
	if (Spec->Ability && Spec->Ability->IsA<UTerGameplayAbility_Attack>())
	{
		AActor* Avatar = GetAvatarActor();
		UTerComboComponent* Combo = Avatar ? Avatar->FindComponentByClass<UTerComboComponent>() : nullptr;
		if (Combo && Combo->IsAttacking())
		{
			Combo->QueueAttack(Spec->Handle);
			return;
		}
	}
	if (Spec->IsActive())
	{
		AbilitySpecInputPressed(*Spec);

		// Lets WaitInputPress tasks in the active ability observe the press.
		InvokeReplicatedEvent(EAbilityGenericReplicatedEvent::InputPressed, Spec->Handle, GetActivationPredictionKey(*Spec));
	}
	else
	{
		TryActivateAbility(Spec->Handle);
	}
}

void UTerAbilitySystemComponent::AbilityInputTagReleased(const FGameplayTag& InputTag)
{
	ABILITYLIST_SCOPE_LOCK();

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
