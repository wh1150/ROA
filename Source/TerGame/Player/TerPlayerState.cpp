#include "Player/TerPlayerState.h"

#include "AbilitySystem/TerAbilitySet.h"
#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "GameplayEffectTypes.h"

ATerPlayerState::ATerPlayerState(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	AbilitySystemComponent = CreateDefaultSubobject<UTerAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AbilitySystemComponent->SetIsReplicated(true);
	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Mixed);
}

UAbilitySystemComponent* ATerPlayerState::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

void ATerPlayerState::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	ResetCurrentAttackPreset();

	check(AbilitySystemComponent);
	AbilitySystemComponent->InitAbilityActorInfo(this, GetPawn());
	GrantAbilitySets();
}

void ATerPlayerState::SetCurrentAttackPreset(const UTerAttackMotionPreset* Preset)
{
	Spec.SetCurrentAttackPreset(Preset, this);
}

void ATerPlayerState::ResetCurrentAttackPreset()
{
	Spec.ResetCurrentAttackPreset(this);
}

void ATerPlayerState::GrantAbilitySets()
{
	if (bAbilitySetsGranted || !HasAuthority() || !AbilitySystemComponent)
	{
		return;
	}

	bAbilitySetsGranted = true;
	for (const UTerAbilitySet* AbilitySet : AbilitySets)
	{
		if (AbilitySet)
		{
			AbilitySet->GiveToAbilitySystem(AbilitySystemComponent);
		}
	}
}
