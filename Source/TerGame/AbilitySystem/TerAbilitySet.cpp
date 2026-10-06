// Copyright Epic Games, Inc. All Rights Reserved.

#include "AbilitySystem/TerAbilitySet.h"

#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "GameFramework/Actor.h"

void UTerAbilitySet::GiveToAbilitySystem(UTerAbilitySystemComponent* AbilitySystemComponent, UObject* SourceObject) const
{
	if (!AbilitySystemComponent)
	{
		return;
	}

	const AActor* OwnerActor = AbilitySystemComponent->GetOwner();
	if (!OwnerActor || !OwnerActor->HasAuthority())
	{
		return;
	}

	for (const FTerAbilitySet_GameplayAbility& AbilityEntry : GrantedGameplayAbilities)
	{
		if (AbilityEntry.Ability)
		{
			const int32 AbilityLevel = FMath::Max(1, AbilityEntry.AbilityLevel);
			FGameplayAbilitySpec AbilitySpec(AbilityEntry.Ability, AbilityLevel, INDEX_NONE, SourceObject);
			if (AbilityEntry.InputTag.IsValid())
			{
				AbilitySpec.GetDynamicSpecSourceTags().AddTag(AbilityEntry.InputTag);
			}
			AbilitySystemComponent->GiveAbility(AbilitySpec);
		}
	}

	for (const FTerAbilitySet_GameplayEffect& EffectEntry : GrantedGameplayEffects)
	{
		if (EffectEntry.GameplayEffect)
		{
			FGameplayEffectContextHandle EffectContext = AbilitySystemComponent->MakeEffectContext();
			if (SourceObject)
			{
				EffectContext.AddSourceObject(SourceObject);
			}

			const float EffectLevel = FMath::Max(0.0f, EffectEntry.EffectLevel);
			const FGameplayEffectSpecHandle EffectSpec = AbilitySystemComponent->MakeOutgoingSpec(
				EffectEntry.GameplayEffect,
				EffectLevel,
				EffectContext);

			if (EffectSpec.IsValid())
			{
				AbilitySystemComponent->ApplyGameplayEffectSpecToSelf(*EffectSpec.Data.Get());
			}
		}
	}
}
