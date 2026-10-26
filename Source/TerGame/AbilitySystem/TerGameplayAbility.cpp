// Copyright Epic Games, Inc. All Rights Reserved.

#include "AbilitySystem/TerGameplayAbility.h"
#include "AbilitySystemComponent.h"
#include "Player/Event/TerPlayerEventLibrary.h"
#include "Player/Event/TerPlayerEventTags.h"
#include "Player/TerPlayerState.h"

UTerGameplayAbility::UTerGameplayAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
}

void UTerGameplayAbility::SendPlayerAbilityEvent(UAbilitySystemComponent* ASC, FGameplayTag EventTag, float Magnitude) const
{
	ATerPlayerState* Player = ASC ? Cast<ATerPlayerState>(ASC->GetOwnerActor()) : nullptr;
	if (!Player || Player->GetAbilitySystemComponent() != ASC) return;
	FGameplayEventData Payload;
	Payload.Instigator = ASC->GetAvatarActor() ? ASC->GetAvatarActor() : Player;
	Payload.InstigatorTags = GetAssetTags();
	Payload.OptionalObject = this;
	Payload.EventMagnitude = Magnitude;
	UTerPlayerEventLibrary::SendPlayerGameplayEvent(Player, EventTag, Payload);
}

void UTerGameplayAbility::NotifyPlayerAbilityActivated(UAbilitySystemComponent* ASC)
{
	++PlayerActivationSerial;
	bPlayerCommitEventSent = false;
	SendPlayerAbilityEvent(ASC, TerPlayerEventTags::Ability_Activated);
}

void UTerGameplayAbility::NotifyPlayerAbilityEnded(UAbilitySystemComponent* ASC, bool bWasCancelled)
{
	SendPlayerAbilityEvent(ASC, TerPlayerEventTags::Ability_Ended, bWasCancelled ? 1.0f : 0.0f);
}

bool UTerGameplayAbility::CommitAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, FGameplayTagContainer* OptionalRelevantTags)
{
	const uint32 Serial = PlayerActivationSerial;
	const bool bCommitted = Super::CommitAbility(Handle, ActorInfo, ActivationInfo, OptionalRelevantTags);
	if (bCommitted && !bPlayerCommitEventSent && Serial == PlayerActivationSerial)
	{
		bPlayerCommitEventSent = true;
		SendPlayerAbilityEvent(ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr, TerPlayerEventTags::Ability_Committed);
	}
	return bCommitted;
}
