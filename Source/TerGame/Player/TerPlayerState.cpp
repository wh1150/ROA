#include "Player/TerPlayerState.h"

#include "AbilitySystem/TerAbilitySet.h"
#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "Engine/GameInstance.h"
#include "GameplayEffectTypes.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Items/QuickBar/TerQuickBarComponent.h"
#include "Player/Component/TerEquipmentManagerComponent.h"
#include "Player/Component/TerInventoryManagerComponent.h"
#include "Save/TerSaveGameSubsystem.h"
#include "TerLogChannels.h"

ATerPlayerState::ATerPlayerState(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	AbilitySystemComponent = CreateDefaultSubobject<UTerPlayerAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AbilitySystemComponent->SetIsReplicated(true);
	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Mixed);
	PlayerAttributes = CreateDefaultSubobject<UTerPlayerAttributeSet>(TEXT("PlayerAttributes"));

	EquipmentManagerComponent = CreateDefaultSubobject<UTerEquipmentManagerComponent>(TEXT("EquipmentManagerComponent"));
	InventoryManagerComponent = CreateDefaultSubobject<UTerInventoryManagerComponent>(TEXT("InventoryManagerComponent"));
	QuickBarComponent = CreateDefaultSubobject<UTerQuickBarComponent>(TEXT("QuickBarComponent"));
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

void ATerPlayerState::BeginPlay()
{
	Super::BeginPlay();
	UpdateSaveSectionBundleReady();
	if (HasAuthority() && !bSaveSectionBundleReady)
	{
		UE_LOG(LogTer, Warning, TEXT("Ter.SaveGame: PlayerState '%s' began play before its Inventory, Equipment, and QuickBar save sections were ready."), *GetNameSafe(this));
	}
}

void ATerPlayerState::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr)
	{
		GameInstance->GetSubsystem<UTerSaveGameSubsystem>()->EndRuntime(this);
	}
	bSaveSectionBundleReady = false;
	Super::EndPlay(EndPlayReason);
}

void ATerPlayerState::UpdateSaveSectionBundleReady()
{
	if (bSaveSectionBundleReady || !HasAuthority() || !InventoryManagerComponent || !EquipmentManagerComponent || !QuickBarComponent)
	{
		return;
	}

	UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	UTerSaveGameSubsystem* SaveSubsystem = GameInstance ? GameInstance->GetSubsystem<UTerSaveGameSubsystem>() : nullptr;
	if (!SaveSubsystem || !SaveSubsystem->IsSaveSectionParticipantRegistered(InventoryManagerComponent)
		|| !SaveSubsystem->IsSaveSectionParticipantRegistered(EquipmentManagerComponent)
		|| !SaveSubsystem->IsSaveSectionParticipantRegistered(QuickBarComponent))
	{
		return;
	}

	bSaveSectionBundleReady = true;
	OnSaveSectionBundleReady.Broadcast(this);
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
