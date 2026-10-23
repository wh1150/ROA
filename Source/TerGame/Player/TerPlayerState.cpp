#include "Player/TerPlayerState.h"

#include "AbilitySystem/TerAbilitySet.h"
#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "AbilitySystem/TerPlayerAttributeDefaults.h"
#include "Engine/GameInstance.h"
#include "GameplayEffectTypes.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Items/Fragment/TerItemFragment_Equippable.h"
#include "Items/Fragment/TerItemFragment_Rechargeable.h"
#include "Items/QuickBar/TerQuickBarComponent.h"
#include "Player/Component/TerEquipmentManagerComponent.h"
#include "Player/Component/TerInventoryManagerComponent.h"
#include "Player/TerPlayerTags.h"
#include "Player/TerPlayerUIMessages.h"
#include "GameFramework/PlayerController.h"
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
	if (HasAuthority() && AttributeDefaults)
	{
		AbilitySystemComponent->SetNumericAttributeBase(UTerPlayerAttributeSet::GetMaxPowerAttribute(),
			FMath::Max(0.0f, AttributeDefaults->MaxPower));
		AbilitySystemComponent->SetNumericAttributeBase(UTerPlayerAttributeSet::GetMaxHealthAttribute(),
			FMath::Max(1.0f, AttributeDefaults->MaxHealth));
		AbilitySystemComponent->SetNumericAttributeBase(UTerPlayerAttributeSet::GetMaxPoiseAttribute(),
			FMath::Max(1.0f, AttributeDefaults->MaxPoise));
		AbilitySystemComponent->SetNumericAttributeBase(UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute(),
			FMath::Max(0.0f, AttributeDefaults->MaxRegenerativeArmor));
		AbilitySystemComponent->SetNumericAttributeBase(UTerPlayerAttributeSet::GetAttackPowerAttribute(),
			FMath::Max(0.0f, AttributeDefaults->AttackPower));
		AbilitySystemComponent->SetNumericAttributeBase(UTerPlayerAttributeSet::GetImpactPowerAttribute(),
			FMath::Max(0.0f, AttributeDefaults->ImpactPower));
		AbilitySystemComponent->SetNumericAttributeBase(UTerPlayerAttributeSet::GetDashMaxChargesBonusAttribute(),
			AttributeDefaults->DashMaxChargesBonus);
		AbilitySystemComponent->SetNumericAttributeBase(UTerPlayerAttributeSet::GetDashDistanceMultiplierAttribute(),
			AttributeDefaults->DashDistanceMultiplier);
		AbilitySystemComponent->SetNumericAttributeBase(UTerPlayerAttributeSet::GetPerfectGuardDurationBonusAttribute(),
			AttributeDefaults->PerfectGuardDurationBonus);
		AbilitySystemComponent->SetNumericAttributeBase(UTerPlayerAttributeSet::GetNormalTargetDamageBonusAttribute(),
			AttributeDefaults->NormalTargetDamageBonus);
		AbilitySystemComponent->SetNumericAttributeBase(UTerPlayerAttributeSet::GetEliteTargetDamageBonusAttribute(),
			AttributeDefaults->EliteTargetDamageBonus);
		AbilitySystemComponent->SetNumericAttributeBase(UTerPlayerAttributeSet::GetBossTargetDamageBonusAttribute(),
			AttributeDefaults->BossTargetDamageBonus);

		AbilitySystemComponent->SetNumericAttributeBase(UTerPlayerAttributeSet::GetHealthAttribute(), PlayerAttributes->GetMaxHealth());
		AbilitySystemComponent->SetNumericAttributeBase(UTerPlayerAttributeSet::GetPoiseAttribute(), PlayerAttributes->GetMaxPoise());
		AbilitySystemComponent->SetNumericAttributeBase(UTerPlayerAttributeSet::GetRegenerativeArmorAttribute(),
			PlayerAttributes->GetMaxRegenerativeArmor());
	}
	GrantAbilitySets();

	// Temporary default loadout scaffold. Definitions are granted to Inventory before the normal ItemInstance equip path.
	if (HasAuthority() && EquipmentManagerComponent && InventoryManagerComponent)
	{
		const auto GrantAndEquipDefault = [this](const UTerItemDefinition* ItemDefinition)
		{
			if (!ItemDefinition)
			{
				return;
			}
			const UTerItemFragment_Equippable* Equippable = ItemDefinition->FindFragment<UTerItemFragment_Equippable>();
			if (!Equippable || !FTerEquipmentSlot::IsValidSlotType(Equippable->SlotType))
			{
				UE_LOG(LogTer, Warning, TEXT("Cannot equip default item '%s': a valid Equippable SlotType is required."), *GetNameSafe(ItemDefinition));
				return;
			}
			if (InventoryManagerComponent->AddItemDefinition(ItemDefinition, 1) != 1)
			{
				return;
			}
			const TArray<UTerItemInstance*> Items = InventoryManagerComponent->GetItemsByDefinition(ItemDefinition);
			if (!Items.IsEmpty())
			{
				EquipmentManagerComponent->EquipItem(Items.Last(), FTerEquipmentSlot(Equippable->SlotType, 0));
			}
		};
		GrantAndEquipDefault(DefaultWeaponItemDefinition);
		GrantAndEquipDefault(AdditionalDefaultWeaponItemDefinition);
	}
}

void ATerPlayerState::BeginPlay()
{
	Super::BeginPlay();
	// QuickBar initializes its slots during component BeginPlay, before this default assignment.
	if (HasAuthority() && InventoryManagerComponent && QuickBarComponent && DefaultRechargeableItemDefinition)
	{
		if (!DefaultRechargeableItemDefinition->FindFragment<UTerItemFragment_Rechargeable>())
		{
			UE_LOG(LogTer, Warning, TEXT("Cannot grant default rechargeable item '%s': a Rechargeable Fragment is required."),
				*GetNameSafe(DefaultRechargeableItemDefinition));
		}
		else if (InventoryManagerComponent->AddItemDefinition(DefaultRechargeableItemDefinition, 1) != 1)
		{
			UE_LOG(LogTer, Warning, TEXT("Cannot grant default rechargeable item '%s' to Inventory."),
				*GetNameSafe(DefaultRechargeableItemDefinition));
		}
		else
		{
			const TArray<UTerItemInstance*> Items = InventoryManagerComponent->GetItemsByDefinition(DefaultRechargeableItemDefinition);
			if (Items.IsEmpty() || !QuickBarComponent->AssignItemToSlot(0, Items.Last()))
			{
				UE_LOG(LogTer, Warning, TEXT("Cannot assign default rechargeable item '%s' to QuickBar slot 1; the granted item remains in Inventory."),
					*GetNameSafe(DefaultRechargeableItemDefinition));
			}
		}
	}
    StartHealthMessages();
	UpdateSaveSectionBundleReady();
	if (HasAuthority() && !bSaveSectionBundleReady)
	{
		UE_LOG(LogTer, Warning, TEXT("Ter.SaveGame: PlayerState '%s' began play before its Inventory, Equipment, and QuickBar save sections were ready."), *GetNameSafe(this));
	}
}

void ATerPlayerState::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    StopHealthMessages();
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
	const FTerEquipmentSlot EquipmentSlot,
	const UTerAttackMotionPreset* Preset)
{
	Spec.SetAttackPresetForSlot(EquipmentSlot, Preset, this);
}

void ATerPlayerState::ClearAttackPresetForSlot(const FTerEquipmentSlot EquipmentSlot)
{
	Spec.ClearAttackPresetForSlot(EquipmentSlot, this);
}

void ATerPlayerState::ResetCurrentAttackPreset()
{
	Spec.ResetCurrentAttackPreset(this);
}

bool ATerPlayerState::TryEquipBurstSlotUpgradeModule(
	const FGameplayTag AttackTag,
	UTerBurstSlotUpgradeModuleData* Module,
	FString& OutError)
{
	if (!Spec.TryEquipBurstSlotUpgradeModule(AttackTag, Module, OutError))
	{
		return false;
	}
	EquipmentManagerComponent->NotifyEquipmentActorsChanged();
	return true;
}

UTerBurstSlotUpgradeModuleData* ATerPlayerState::GetEquippedBurstSlotUpgradeModule(
	const FGameplayTag AttackTag) const
{
	return Spec.GetEquippedBurstSlotUpgradeModule(AttackTag);
}

bool ATerPlayerState::UnequipBurstSlotUpgradeModule(const FGameplayTag AttackTag)
{
	if (!Spec.UnequipBurstSlotUpgradeModule(AttackTag))
	{
		return false;
	}
	EquipmentManagerComponent->NotifyEquipmentActorsChanged();
	return true;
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

void ATerPlayerState::StartHealthMessages()
{
    if (HealthChangedHandle.IsValid() || !UGameplayMessageSubsystem::HasInstance(this)) return;
    HealthChangedHandle = AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(
        UTerPlayerAttributeSet::GetHealthAttribute()).AddUObject(this, &ThisClass::HandleHealthChanged);
    MaxHealthChangedHandle = AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(
        UTerPlayerAttributeSet::GetMaxHealthAttribute()).AddUObject(this, &ThisClass::HandleHealthChanged);
    RegenerativeArmorChangedHandle = AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(
        UTerPlayerAttributeSet::GetRegenerativeArmorAttribute()).AddUObject(
            this, &ThisClass::HandleHealthChanged);
    MaxRegenerativeArmorChangedHandle = AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(
        UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute()).AddUObject(
            this, &ThisClass::HandleHealthChanged);
    HealthRequestHandle = UGameplayMessageSubsystem::Get(this).RegisterListener(
        TerPlayerTags::UI_Health_Request, this, &ThisClass::HandleHealthRequest);
    BroadcastHealth();
}

void ATerPlayerState::StopHealthMessages()
{
    AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(
        UTerPlayerAttributeSet::GetHealthAttribute()).Remove(HealthChangedHandle);
    AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(
        UTerPlayerAttributeSet::GetMaxHealthAttribute()).Remove(MaxHealthChangedHandle);
    HealthChangedHandle.Reset();
    MaxHealthChangedHandle.Reset();
    AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(
        UTerPlayerAttributeSet::GetRegenerativeArmorAttribute()).Remove(RegenerativeArmorChangedHandle);
    AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(
        UTerPlayerAttributeSet::GetMaxRegenerativeArmorAttribute()).Remove(
            MaxRegenerativeArmorChangedHandle);
    RegenerativeArmorChangedHandle.Reset();
    MaxRegenerativeArmorChangedHandle.Reset();
    HealthRequestHandle.Unregister();
}

void ATerPlayerState::BroadcastHealth()
{
    FTerPlayerUIHealthMessage Message;
    Message.PlayerState = this;
    Message.HP = PlayerAttributes->GetHealth();
    Message.MaxHP = PlayerAttributes->GetMaxHealth();
    Message.RegenerativeArmor = PlayerAttributes->GetRegenerativeArmor();
    Message.MaxRegenerativeArmor = PlayerAttributes->GetMaxRegenerativeArmor();
    UGameplayMessageSubsystem::Get(this).BroadcastMessage(TerPlayerTags::UI_Health_Changed, Message);
}

void ATerPlayerState::HandleHealthChanged(const FOnAttributeChangeData& Data)
{
    BroadcastHealth();
}

void ATerPlayerState::HandleHealthRequest(FGameplayTag Channel, const FTerPlayerUIHealthRequest& Message)
{
    if (Message.PlayerController && Message.PlayerController->PlayerState == this) BroadcastHealth();
}
