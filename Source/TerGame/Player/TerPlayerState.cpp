#include "Player/TerPlayerState.h"

#include "AbilitySystem/TerAbilitySet.h"
#include "AbilitySystem/TerAbilitySystemComponent.h"
#include "GameplayEffectTypes.h"
#include "Items/TerItemDefinition.h"
#include "Player/Component/TerEquipmentManagerComponent.h"
#include "Player/Component/TerInventoryManagerComponent.h"

ATerPlayerState::ATerPlayerState(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	AbilitySystemComponent = CreateDefaultSubobject<UTerAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AbilitySystemComponent->SetIsReplicated(true);
	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Mixed);

	EquipmentManagerComponent = CreateDefaultSubobject<UTerEquipmentManagerComponent>(TEXT("EquipmentManagerComponent"));
	InventoryManagerComponent = CreateDefaultSubobject<UTerInventoryManagerComponent>(TEXT("InventoryManagerComponent"));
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

	// Temporary debug-only gameplay entry scaffold. Inventory/UI equipment selection will replace this path.
	if (HasAuthority() && EquipmentManagerComponent)
	{
		if (DefaultWeaponItemDefinition)
		{
			EquipmentManagerComponent->ApplyItemDefinition(DefaultWeaponItemDefinition);
		}
		if (AdditionalDefaultWeaponItemDefinition)
		{
			EquipmentManagerComponent->ApplyItemDefinition(AdditionalDefaultWeaponItemDefinition);
		}
	}
}

void ATerPlayerState::SetAttackPresetForSlot(
	const ETerEquipmentSlot EquipmentSlot,
	const UTerAttackMotionPreset* Preset)
{
	Spec.SetAttackPresetForSlot(EquipmentSlot, Preset, this);
}

void ATerPlayerState::ClearAttackPresetForSlot(const ETerEquipmentSlot EquipmentSlot)
{
	Spec.ClearAttackPresetForSlot(EquipmentSlot, this);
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
