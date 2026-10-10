#include "Player/TerPlayerState.h"

#include "AbilitySystem/TerAbilitySet.h"
#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "GameplayEffectTypes.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Player/Component/TerEquipmentManagerComponent.h"
#include "Player/Component/TerInventoryManagerComponent.h"

ATerPlayerState::ATerPlayerState(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	AbilitySystemComponent = CreateDefaultSubobject<UTerPlayerAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AbilitySystemComponent->SetIsReplicated(true);
	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Mixed);
	PlayerAttributes = CreateDefaultSubobject<UTerPlayerAttributeSet>(TEXT("PlayerAttributes"));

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

	// Temporary default loadout scaffold. Definitions are granted to Inventory before the normal ItemInstance equip path.
	if (HasAuthority() && EquipmentManagerComponent && InventoryManagerComponent)
	{
		const auto GrantAndEquipDefault = [this](const UTerItemDefinition* ItemDefinition)
		{
			if (!ItemDefinition || InventoryManagerComponent->AddItemDefinition(ItemDefinition, 1) != 1)
			{
				return;
			}
			const TArray<UTerItemInstance*> Items = InventoryManagerComponent->GetItemsByDefinition(ItemDefinition);
			if (!Items.IsEmpty())
			{
				EquipmentManagerComponent->EquipItem(Items.Last());
			}
		};
		GrantAndEquipDefault(DefaultWeaponItemDefinition);
		GrantAndEquipDefault(AdditionalDefaultWeaponItemDefinition);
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
