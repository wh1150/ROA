#include "Player/TerPlayerState.h"
#include "Player/Component/TerCharacterMovementComponent.h"
#include "GameFramework/Character.h"
#include "TimerManager.h"

#include "AbilitySystem/TerAbilitySet.h"
#include "AbilitySystem/TerPlayerAbilitySystemComponent.h"
#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "AbilitySystem/TerPlayerAttributeDefaults.h"
#include "Engine/GameInstance.h"
#include "GameplayEffectTypes.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Items/Fragment/TerItemFragment_Equippable.h"
#include "Items/Equipment/TerEquipmentValidation.h"
#include "Items/Fragment/TerItemFragment_Rechargeable.h"
#include "Items/QuickBar/TerQuickBarComponent.h"
#include "Player/Component/TerEquipmentManagerComponent.h"
#include "Player/Component/TerInventoryManagerComponent.h"
#include "Player/Feature/TerFeatureAccessComponent.h"
#include "Player/TerPlayerTags.h"
#include "Player/TerPlayerUIMessages.h"
#include "GameFramework/PlayerController.h"
#include "Save/TerSaveGameSubsystem.h"
#include "World/Objective/TerObjectiveTrackerComponent.h"
#include "Currency/TerCurrencyComponent.h"
#include "Skill/TerSkillComponent.h"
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
	ObjectiveTrackerComponent = CreateDefaultSubobject<UTerObjectiveTrackerComponent>(TEXT("ObjectiveTrackerComponent"));
	SkillComponent = CreateDefaultSubobject<UTerSkillComponent>(TEXT("SkillComponent"));
	CurrencyComponent = CreateDefaultSubobject<UTerCurrencyComponent>(TEXT("CurrencyComponent"));
	FeatureAccessComponent = CreateDefaultSubobject<UTerFeatureAccessComponent>(TEXT("FeatureAccessComponent"));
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
		AbilitySystemComponent->SetNumericAttributeBase(UTerPlayerAttributeSet::GetAttackSpeedMultiplierAttribute(),
			AttributeDefaults->AttackSpeedMultiplier);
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
		const auto GrantAndEquipDefault = [this](const UTerItemDefinition* ItemDefinition, bool bEquip)
		{
			if (!ItemDefinition)
			{
				return;
			}
			const UTerItemFragment_Equippable* Equippable = ItemDefinition->FindFragment<UTerItemFragment_Equippable>();
			const FGameplayTag SlotType = Equippable ? Equippable->GetSlotType(*ItemDefinition) : FGameplayTag();
			if (!FTerEquipmentSlot::IsValidSlotType(SlotType))
			{
				FString Error;
				if (!Equippable)
				{
					Error = TerEquipmentValidation::Message(TerEquipmentValidation::Path(ItemDefinition, TEXT("Equippable")), TEXT("Equippable Fragment가 없음"));
				}
				else if (SlotType.IsValid() || Equippable->ResolveRow(*ItemDefinition, Error))
				{
					Error = TerEquipmentValidation::Message(TerEquipmentValidation::Path(ItemDefinition, TEXT("Equippable.EquipmentTable.SlotType")),
						TEXT("슬롯 종류가 비어 있거나 유효하지 않음"), SlotType.ToString());
				}
				UE_LOG(LogTer, Warning, TEXT("%s"), *Error);
				return;
			}
			if (InventoryManagerComponent->AddItemDefinition(ItemDefinition, 1) != 1)
			{
				return;
			}
			const TArray<UTerItemInstance*> Items = InventoryManagerComponent->GetItemsByDefinition(ItemDefinition);
			if (bEquip && !Items.IsEmpty())
			{
				EquipmentManagerComponent->EquipItem(Items.Last(), FTerEquipmentSlot(SlotType, 0));
			}
		};
		GrantAndEquipDefault(DefaultWeaponItemDefinition, bAutoEquipDefaultWeapons);
		GrantAndEquipDefault(AdditionalDefaultWeaponItemDefinition, bAutoEquipDefaultWeapons);
		// 기본 외형(머리/헤어/몸통/팔/다리/의상, 머리띠, 무릎, 날개1)은 항상 장착한다. 새 게임만: 세이브를 불러오면 세이브 내용으로 바뀐다.
		for (const UTerItemDefinition* Appearance : DefaultAppearanceItemDefinitions)
		{
			GrantAndEquipDefault(Appearance, true);
		}
		// 갖고만 시작하는 외형(날개2, 꼬리1): 외형 화면에서 골라 끼운다.
		for (const UTerItemDefinition* Appearance : DefaultAppearanceOwnedItemDefinitions)
		{
			GrantAndEquipDefault(Appearance, false);
		}
	}
}

void ATerPlayerState::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority())
	{
		if (UTerSaveGameSubsystem* Save = GetGameInstance()->GetSubsystem<UTerSaveGameSubsystem>())
		{
			SaveSectionsAppliedHandle = Save->OnSaveSectionsApplied.AddUObject(this, &ThisClass::HandleSaveSectionsApplied);
		}
		PotionMaxChargesBonusChangedHandle = AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(
			UTerPlayerAttributeSet::GetPotionMaxChargesBonusAttribute()).AddUObject(
				this, &ThisClass::HandlePotionMaxChargesBonusChanged);
	}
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
		UE_LOG(LogTer, Warning, TEXT("Ter.SaveGame: PlayerState '%s' began play before its required save sections were ready."), *GetNameSafe(this));
	}
}

void ATerPlayerState::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    StopHealthMessages();
	AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(
		UTerPlayerAttributeSet::GetPotionMaxChargesBonusAttribute()).Remove(PotionMaxChargesBonusChangedHandle);
	PotionMaxChargesBonusChangedHandle.Reset();
	if (UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr)
	{
		UTerSaveGameSubsystem* Save = GameInstance->GetSubsystem<UTerSaveGameSubsystem>();
		Save->OnSaveSectionsApplied.Remove(SaveSectionsAppliedHandle);
		Save->EndRuntime(this);
	}
	SaveSectionsAppliedHandle.Reset();
	bSaveSectionBundleReady = false;
	Super::EndPlay(EndPlayReason);
}

void ATerPlayerState::HandleSaveSectionsApplied()
{
	// 세이브 불러오기는 인벤토리를 세이브 내용으로 바꾼다. 외형 아이템(기본·보유)이 없는 예전 세이브에서도 외형 화면에서
	// 고를 수 있게, 없는 것만 장착하지 않고 1개씩 지급한다(이미 있으면 아무것도 안 함, 장비 복원 결과는 건드리지 않음).
	if (HasAuthority() && InventoryManagerComponent)
	{
		for (const TArray<TObjectPtr<UTerItemDefinition>>* List : { &DefaultAppearanceItemDefinitions, &DefaultAppearanceOwnedItemDefinitions })
		{
			for (const UTerItemDefinition* Appearance : *List)
			{
				if (Appearance && InventoryManagerComponent->GetItemsByDefinition(Appearance).IsEmpty())
				{
					InventoryManagerComponent->AddItemDefinition(Appearance, 1);
				}
			}
		}
	}
	// 스킬·장비를 포함한 모든 저장 섹션의 최종 값이 적용된 뒤 알린다.
	OnPlayerStateRestored.Broadcast();
}

int32 ATerPlayerState::GetPotionMaxChargesBonus() const
{
	return PlayerAttributes ? FMath::Max(0, FMath::FloorToInt(PlayerAttributes->GetPotionMaxChargesBonus())) : 0;
}

float ATerPlayerState::GetPotionHealBonus() const
{
	return PlayerAttributes ? FMath::Max(0.0f, PlayerAttributes->GetPotionHealBonus()) : 0.0f;
}

void ATerPlayerState::HandlePotionMaxChargesBonusChanged(const FOnAttributeChangeData& Data)
{
	const int32 Delta = FMath::Max(0, FMath::FloorToInt(Data.NewValue)) - FMath::Max(0, FMath::FloorToInt(Data.OldValue));
	if (Delta == 0 || !HasAuthority() || !InventoryManagerComponent) return;
	// 횟수 변경 메시지가 인벤토리를 바꿀 수 있으므로 스냅샷을 순회하고 소유 여부를 다시 확인한다.
	TArray<TObjectPtr<UTerItemInstance>> Items;
	for (const FTerInventoryEntry& Entry : InventoryManagerComponent->GetInventoryEntries()) Items.Add(Entry.GetItemInstance());
	for (UTerItemInstance* Item : Items)
	{
		if (!IsValid(Item) || !InventoryManagerComponent->ContainsItem(Item)) continue;
		const UTerItemDefinition* Definition = Item->GetDefinition();
		if (const auto* Rechargeable = Definition ? Definition->FindFragment<UTerItemFragment_Rechargeable>() : nullptr)
		{
			Rechargeable->ApplyMaxChargesBonusChange(*InventoryManagerComponent, *Item, Delta);
		}
	}
}

void ATerPlayerState::UpdateSaveSectionBundleReady()
{
	if (bSaveSectionBundleReady || !HasAuthority() || !InventoryManagerComponent
		|| !EquipmentManagerComponent || !QuickBarComponent || !SkillComponent || !CurrencyComponent
		|| !FeatureAccessComponent)
	{
		return;
	}

	UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	UTerSaveGameSubsystem* SaveSubsystem = GameInstance ? GameInstance->GetSubsystem<UTerSaveGameSubsystem>() : nullptr;
	if (!SaveSubsystem || !SaveSubsystem->IsSaveSectionParticipantRegistered(InventoryManagerComponent)
		|| !SaveSubsystem->IsSaveSectionParticipantRegistered(EquipmentManagerComponent)
		|| !SaveSubsystem->IsSaveSectionParticipantRegistered(QuickBarComponent)
		|| !SaveSubsystem->IsSaveSectionParticipantRegistered(SkillComponent)
		|| !SaveSubsystem->IsSaveSectionParticipantRegistered(CurrencyComponent)
		|| !SaveSubsystem->IsSaveSectionParticipantRegistered(FeatureAccessComponent))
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
    DashRequestHandle = UGameplayMessageSubsystem::Get(this).RegisterListener(
        TerPlayerTags::UI_Dash_Request, this, &ThisClass::HandleDashRequest);
    DashMaximumChangedHandle = AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(
        UTerPlayerAttributeSet::GetDashMaxChargesBonusAttribute()).AddUObject(
            this, &ThisClass::HandleDashMaximumChanged);
    DashTagsChangedHandle = AbilitySystemComponent->RegisterGenericGameplayTagEvent().AddUObject(
        this, &ThisClass::HandleDashTagsChanged);
    BroadcastHealth();
    BroadcastDashCharges();
}

void ATerPlayerState::StopHealthMessages()
{
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(DashRefreshTimer);
    AbilitySystemComponent->RegisterGenericGameplayTagEvent().Remove(DashTagsChangedHandle);
    DashTagsChangedHandle.Reset();
    DashRequestHandle.Unregister();
    AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(
        UTerPlayerAttributeSet::GetDashMaxChargesBonusAttribute()).Remove(DashMaximumChangedHandle);
    DashMaximumChangedHandle.Reset();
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

void ATerPlayerState::BroadcastDashCharges(bool bForce)
{
    if (const ACharacter* Character = Cast<ACharacter>(GetPawn()))
    {
        if (const auto* Movement = Cast<UTerCharacterMovementComponent>(Character->GetCharacterMovement()))
        {
            Movement->BroadcastDashCharges(bForce);
        }
    }
}

void ATerPlayerState::HandleDashMaximumChanged(const FOnAttributeChangeData& Data)
{
    BroadcastDashCharges();
}

void ATerPlayerState::HandleDashRequest(FGameplayTag Channel, const FTerPlayerUIDashRequest& Message)
{
    if (Message.PlayerController && Message.PlayerController->PlayerState == this)
    {
        BroadcastDashCharges(true);
    }
}

void ATerPlayerState::HandleDashTagsChanged(FGameplayTag Tag, int32 Count)
{
    // 상태 갱신 중간을 판정하지 않고 같은 프레임의 태그 변경을 다음 Tick 한 번으로 합친다.
    if (GetPawn() && GetWorld() && !DashRefreshTimer.IsValid())
    {
        DashRefreshTimer = GetWorld()->GetTimerManager().SetTimerForNextTick(
            this, &ThisClass::FlushDashState);
    }
}

void ATerPlayerState::FlushDashState()
{
    DashRefreshTimer.Invalidate();
    BroadcastDashCharges();
}
