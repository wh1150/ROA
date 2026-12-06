// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/Component/TerEquipmentManagerComponent.h"
#include "Items/Equipment/TerEquipmentValidation.h"
#include "UObject/UnrealType.h"
#include "UObject/StrongObjectPtr.h"
#include "Items/Equipment/TerEquipmentSetDefinition.h"
#include "Items/Equipment/TerEquipmentEffectRuntime.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "AbilitySystem/TerGameplayAbility_EquipmentScript.h"
#include "AbilitySystem/TerGameplayAbility_EquipmentPassive.h"
#include "GameplayAbilitySpec.h"
#include "GameplayEffect.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Items/Equipment/TerEquipmentInstance.h"
#include "Items/Fragment/TerItemFragment_AnimationData.h"
#include "Items/Fragment/TerItemFragment_Equippable.h"
#include "Items/Fragment/TerItemFragment_EquipmentEffects.h"
#include "Items/Fragment/TerItemFragment_WeaponPresentation.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Items/TerItemRowData.h"
#include "Items/TerItemTags.h"
#include "Items/TerItemMessages.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Player/Combat/Data/TerAttackMotionPreset.h"
#include "Player/Combat/Data/TerBurstSlotUpgradeModuleData.h"
#include "Items/Fragment/TerItemFragment_BurstSlotUpgradeModule.h"
#include "Player/Combat/Data/TerGuardMotionData.h"
#include "Player/Component/TerWeaponPresentationComponent.h"
#include "Player/Component/TerEquipmentActorComponent.h"
#include "Player/Component/TerInventoryManagerComponent.h"
#include "Player/TerPlayerState.h"
#include "Save/TerSaveGameSubsystem.h"
#include "TransformMotion/TerPresentationActor.h"
#include "System/TerAssetManager.h"
#include "TerLogChannels.h"
#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerEquipmentManagerComponent)

namespace TerEquipmentManagerComponentPrivate
{
	UAbilitySystemComponent* GetAbilitySystem(const AActor* Owner)
	{
		const IAbilitySystemInterface* Interface = Cast<IAbilitySystemInterface>(Owner);
		return Interface ? Interface->GetAbilitySystemComponent() : nullptr;
	}

	bool GetPowerCost(const UTerItemDefinition& Definition, float& OutCost, FString& OutError)
	{
		OutCost = 0.0f;
		const auto* Equippable = Definition.FindFragment<UTerItemFragment_Equippable>();
		return !Equippable || Equippable->GetPowerCost(Definition, OutCost, OutError);
	}

	bool ResolveLoadedEquippedAssets(
		const UTerItemDefinition* ItemDefinition,
		FString& OutError,
		TArray<TObjectPtr<UObject>>* OutAssets)
	{
		if (OutAssets) OutAssets->Reset();
		OutError.Reset();
		if (!IsValid(ItemDefinition))
		{
			OutError = TerEquipmentValidation::Message(TerEquipmentValidation::Path(ItemDefinition, TEXT("ItemDefinition")), TEXT("아이템 정의가 유효하지 않음"));
			return false;
		}

		TArray<FSoftObjectPath> EquippedPaths;
		const FPrimaryAssetId DefinitionId = ItemDefinition->GetPrimaryAssetId();
		if (!DefinitionId.IsValid()
			|| !UTerAssetManager::Get().GetPrimaryAssetLoadList(EquippedPaths, DefinitionId, { FTerBundles::Equipped }, false))
		{
			OutError = TerEquipmentValidation::Message(TerEquipmentValidation::Path(ItemDefinition, TEXT("ItemDefinition.PrimaryAssetId")), TEXT("AssetManager에 등록되지 않음"), DefinitionId.ToString(), TEXT("registered PrimaryAssetId"));
			return false;
		}
		for (const FSoftObjectPath& Path : EquippedPaths)
		{
			UObject* Asset = Path.ResolveObject();
			if (!Asset)
			{
				OutError = TerEquipmentValidation::Message(TerEquipmentValidation::Path(ItemDefinition, TEXT("ItemDefinition.Equipped")), TEXT("에셋이 로드되지 않음"), Path.ToString(), TEXT("resident asset"));
				if (OutAssets) OutAssets->Reset();
				return false;
			}
			if (OutAssets) OutAssets->Add(Asset);
		}
		return true;
	}

}

UTerEquipmentManagerComponent::UTerEquipmentManagerComponent()
{
	const auto AddSlot = [this](FGameplayTag SlotType, FGameplayTag EquippedTag, const FText& DisplayName)
	{
		FTerEquipmentSlotLayout& Entry = SlotLayout.AddDefaulted_GetRef();
		Entry.SlotType = SlotType;
		Entry.EquippedTag = EquippedTag;
		Entry.DisplayName = DisplayName;
	};
	AddSlot(TerEquipmentSlotTags::Weapon_Katana, TerItemTags::Equipment_Equipped_Katana, NSLOCTEXT("TerEquipmentSlots", "Weapon_Katana", "Katana"));
	AddSlot(TerEquipmentSlotTags::Weapon_GreatSword, TerItemTags::Equipment_Equipped_GreatSword, NSLOCTEXT("TerEquipmentSlots", "Weapon_GreatSword", "Great sword"));
	AddSlot(TerEquipmentSlotTags::CharacterModule_Head, TerItemTags::Equipment_Equipped_CharacterModule_Head, NSLOCTEXT("TerEquipmentSlots", "CharacterModule_Head", "Head"));
	AddSlot(TerEquipmentSlotTags::CharacterModule_Torso, TerItemTags::Equipment_Equipped_CharacterModule_Torso, NSLOCTEXT("TerEquipmentSlots", "CharacterModule_Torso", "Torso"));
	AddSlot(TerEquipmentSlotTags::CharacterModule_Arm, TerItemTags::Equipment_Equipped_CharacterModule_Arm, NSLOCTEXT("TerEquipmentSlots", "CharacterModule_Arm", "Arm"));
	AddSlot(TerEquipmentSlotTags::CharacterModule_Leg, TerItemTags::Equipment_Equipped_CharacterModule_Leg, NSLOCTEXT("TerEquipmentSlots", "CharacterModule_Leg", "Leg"));
	AddSlot(TerEquipmentSlotTags::BurstModule, TerItemTags::Equipment_Equipped_BurstModule, NSLOCTEXT("TerEquipmentSlots", "BurstModule", "버스트 모듈"));
	SlotLayout.Last().SlotCount = 4;
	// 외형 칸(2026-11-25, 외형 화면의 스켈레탈/스태틱 탭). 기존 칸 순서를 바꾸지 않게 맨 뒤에 둔다.
	// 이전 외장 프레임 칸(Slot.Frame)은 스태틱 Back(날개)/Tailbone(꼬리)으로 대체됐다. 옛 세이브의 Frame 항목은 로드 때 경고 후 건너뛴다.
	AddSlot(TerEquipmentSlotTags::Skeletal_Head, TerItemTags::Equipment_Equipped_Skeletal_Head, NSLOCTEXT("TerEquipmentSlots", "Skeletal_Head", "머리"));
	AddSlot(TerEquipmentSlotTags::Skeletal_Hair, TerItemTags::Equipment_Equipped_Skeletal_Hair, NSLOCTEXT("TerEquipmentSlots", "Skeletal_Hair", "헤어"));
	AddSlot(TerEquipmentSlotTags::Skeletal_Torso, TerItemTags::Equipment_Equipped_Skeletal_Torso, NSLOCTEXT("TerEquipmentSlots", "Skeletal_Torso", "몸통"));
	AddSlot(TerEquipmentSlotTags::Skeletal_Arm, TerItemTags::Equipment_Equipped_Skeletal_Arm, NSLOCTEXT("TerEquipmentSlots", "Skeletal_Arm", "팔"));
	AddSlot(TerEquipmentSlotTags::Skeletal_Leg, TerItemTags::Equipment_Equipped_Skeletal_Leg, NSLOCTEXT("TerEquipmentSlots", "Skeletal_Leg", "다리"));
	AddSlot(TerEquipmentSlotTags::Skeletal_Outfit, TerItemTags::Equipment_Equipped_Skeletal_Outfit, NSLOCTEXT("TerEquipmentSlots", "Skeletal_Outfit", "의상"));
	// 머리/몸통/팔/다리는 엘리 몸 자체: 교체만 되고 해제는 거부한다(사용자 2026-11-25 "헤어·의상·스태틱만 해제").
	for (FTerEquipmentSlotLayout& Entry : SlotLayout)
	{
		Entry.bSwapOnly |= Entry.SlotType == TerEquipmentSlotTags::Skeletal_Head || Entry.SlotType == TerEquipmentSlotTags::Skeletal_Torso
			|| Entry.SlotType == TerEquipmentSlotTags::Skeletal_Arm || Entry.SlotType == TerEquipmentSlotTags::Skeletal_Leg;
	}
	AddSlot(TerEquipmentSlotTags::Static_HeadDeco, TerItemTags::Equipment_Equipped_Static_HeadDeco, NSLOCTEXT("TerEquipmentSlots", "Static_HeadDeco", "머리 장식"));
	AddSlot(TerEquipmentSlotTags::Static_Shoulder, TerItemTags::Equipment_Equipped_Static_Shoulder, NSLOCTEXT("TerEquipmentSlots", "Static_Shoulder", "견갑"));
	AddSlot(TerEquipmentSlotTags::Static_Back, TerItemTags::Equipment_Equipped_Static_Back, NSLOCTEXT("TerEquipmentSlots", "Static_Back", "등"));
	AddSlot(TerEquipmentSlotTags::Static_Spine, TerItemTags::Equipment_Equipped_Static_Spine, NSLOCTEXT("TerEquipmentSlots", "Static_Spine", "척추"));
	AddSlot(TerEquipmentSlotTags::Static_Tailbone, TerItemTags::Equipment_Equipped_Static_Tailbone, NSLOCTEXT("TerEquipmentSlots", "Static_Tailbone", "꼬리뼈"));
	AddSlot(TerEquipmentSlotTags::Static_Elbow, TerItemTags::Equipment_Equipped_Static_Elbow, NSLOCTEXT("TerEquipmentSlots", "Static_Elbow", "팔꿈치"));
	AddSlot(TerEquipmentSlotTags::Static_Hand, TerItemTags::Equipment_Equipped_Static_Hand, NSLOCTEXT("TerEquipmentSlots", "Static_Hand", "손"));
	AddSlot(TerEquipmentSlotTags::Static_Knee, TerItemTags::Equipment_Equipped_Static_Knee, NSLOCTEXT("TerEquipmentSlots", "Static_Knee", "무릎"));
	AddSlot(TerEquipmentSlotTags::Static_Foot, TerItemTags::Equipment_Equipped_Static_Foot, NSLOCTEXT("TerEquipmentSlots", "Static_Foot", "발"));
}

FTerItemInfoContext UTerEquipmentManagerComponent::GetItemInfoContext() const
{
	FTerItemInfoContext Context;
	for (const FTerEquipmentSlotLayout& Entry : SlotLayout)
	{
		Context.SlotDisplayNames.Add(Entry.SlotType, Entry.DisplayName);
	}
	Context.EquipmentSets = SetSummaries;
	for (const auto& Pair : EquipmentInstances)
	{
		const auto* Instance = Pair.Value.Get();
		const auto* Source = Instance ? Instance->GetEffectSource() : nullptr;
		if (Source && Instance->GetSourceItemInstance())
			Context.EquippedEffectSources.Add(Instance->GetSourceItemInstance()->GetInstanceId(), *Source);
	}
	return Context;
}

FText UTerEquipmentManagerComponent::GetSlotDisplayName(FGameplayTag SlotType) const
{
	for (const auto& Entry : SlotLayout)
		if (Entry.SlotType == SlotType && !Entry.DisplayName.IsEmpty()) return Entry.DisplayName;
	return FText::FromString(SlotType.ToString());
}

void UTerEquipmentManagerComponent::CollectSlotLayoutErrors(TArray<FString>& Errors) const
{
	using namespace TerEquipmentValidation;
	TSet<FGameplayTag> SlotTypes;
	for (int32 Index = 0; Index < SlotLayout.Num(); ++Index)
	{
		const auto& Entry = SlotLayout[Index];
		const FString Location = Path(this, FString::Printf(TEXT("EquipmentManager.SlotLayout[%d]"), Index));
		if ((Entry.SlotType == TerEquipmentSlots::Katana.SlotType || Entry.SlotType == TerEquipmentSlots::GreatSword.SlotType) && Entry.SlotCount != 1)
			Errors.Add(Message(Location + TEXT(".SlotCount"), TEXT("무기 슬롯은 칸이 하나여야 함"), LexToString(Entry.SlotCount), TEXT("1")));
		if (!FTerEquipmentSlot::IsValidSlotType(Entry.SlotType)) Errors.Add(Message(Location + TEXT(".SlotType"), TEXT("슬롯 종류가 유효하지 않음"), Entry.SlotType.ToString(), TEXT("Ter.Item.Equipment.Slot child")));
		if (TerEquipmentSlotCompatibility::IsCommonItemType(Entry.SlotType)) Errors.Add(Message(Location + TEXT(".SlotType"), TEXT("Common은 물리 슬롯에 사용할 수 없음"), Entry.SlotType.ToString(), TEXT("physical slot type")));
		if (Entry.SlotCount < 1) Errors.Add(Message(Location + TEXT(".SlotCount"), TEXT("칸 개수는 양수여야 함"), LexToString(Entry.SlotCount), TEXT(">= 1")));
		if (SlotTypes.Contains(Entry.SlotType)) Errors.Add(Message(Location + TEXT(".SlotType"), TEXT("슬롯 종류가 중복됨"), Entry.SlotType.ToString(), TEXT("unique slot type")));
		if (!Entry.EquippedTag.IsValid()) Errors.Add(Message(Location + TEXT(".EquippedTag"), TEXT("장착 태그가 지정되지 않음")));
		if (Entry.EquippedTag == TerItemTags::Equipment_Equipped) Errors.Add(Message(Location + TEXT(".EquippedTag"), TEXT("장착 태그에 루트를 사용할 수 없음"), Entry.EquippedTag.ToString(), TEXT("Ter.Item.Equipment.Equipped child")));
		if (Entry.EquippedTag.IsValid() && !Entry.EquippedTag.MatchesTag(TerItemTags::Equipment_Equipped)) Errors.Add(Message(Location + TEXT(".EquippedTag"), TEXT("장착 태그의 계층이 다름"), Entry.EquippedTag.ToString(), TEXT("Ter.Item.Equipment.Equipped child")));
		SlotTypes.Add(Entry.SlotType);
	}
}

bool UTerEquipmentManagerComponent::ValidateSlotLayout(FString& OutError) const
{
	TArray<FString> Errors;
	CollectSlotLayoutErrors(Errors);
	OutError = FString::Join(Errors, TEXT("\n"));
	return Errors.IsEmpty();
}

#if WITH_EDITOR
void UTerEquipmentManagerComponent::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	if (PropertyChangedEvent.GetMemberPropertyName() == GET_MEMBER_NAME_CHECKED(UTerEquipmentManagerComponent, SlotLayout))
	{
		bSlotLayoutValidated = false;
		bSlotLayoutValid = false;
		SlotLayoutError.Reset();
	}
	Super::PostEditChangeProperty(PropertyChangedEvent);
}

EDataValidationResult UTerEquipmentManagerComponent::IsDataValid(FDataValidationContext& Context) const
{
	const auto SuperResult = Super::IsDataValid(Context);
	TArray<FString> Errors;
	CollectSlotLayoutErrors(Errors);
	for (int32 Index = 0; Index < SlotLayout.Num(); ++Index)
		if (SlotLayout[Index].DisplayName.IsEmpty()) Context.AddWarning(FText::FromString(TerEquipmentValidation::Message(
			TerEquipmentValidation::Path(this, FString::Printf(TEXT("EquipmentManager.SlotLayout[%d].DisplayName"), Index)), TEXT("표시 이름이 없어 태그를 표시함"))));
	return CombineDataValidationResults(SuperResult, TerEquipmentValidation::Report(Context, Errors));
}
#endif

bool UTerEquipmentManagerComponent::IsValidSlot(const FTerEquipmentSlot EquipmentSlot) const
{
	FString Error;
	if (!EquipmentSlot.IsValid() || !GetCachedSlotLayoutValidity(Error))
	{
		return false;
	}
	for (const FTerEquipmentSlotLayout& Entry : SlotLayout)
	{
		if (Entry.SlotType == EquipmentSlot.SlotType)
		{
			return EquipmentSlot.SlotIndex < Entry.SlotCount;
		}
	}
	return false;
}

bool UTerEquipmentManagerComponent::IsSwapOnlySlot(const FGameplayTag SlotType) const
{
	const FTerEquipmentSlotLayout* Entry = SlotLayout.FindByPredicate(
		[SlotType](const FTerEquipmentSlotLayout& Layout) { return Layout.SlotType == SlotType; });
	return Entry && Entry->bSwapOnly;
}

float UTerEquipmentManagerComponent::GetUsedPower() const
{
	float UsedPower = 0.0f;
	for (const auto& Pair : EquipmentInstances)
	{
		if (Pair.Value)
		{
			UsedPower += Pair.Value->GetAppliedPowerCost();
		}
	}
	return UsedPower;
}

bool UTerEquipmentManagerComponent::ValidateEquipmentDuplicates(const UTerItemInstance* ItemInstance,
	const FTerEquipmentSlot EquipmentSlot) const
{
	const UTerItemDefinition* Definition = ItemInstance ? ItemInstance->GetDefinition() : nullptr;
	const auto* Equippable = Definition ? Definition->FindFragment<UTerItemFragment_Equippable>() : nullptr;
	if (!Equippable) return false;
	bool bAllowDuplicates = Equippable->bAllowDuplicateRowName;
	int32 Before = 0;
	int32 After = 1;
	for (const auto& Pair : EquipmentInstances)
	{
		const UTerItemInstance* Existing = Pair.Value ? Pair.Value->GetSourceItemInstance() : nullptr;
		const UTerItemDefinition* ExistingDefinition = Existing ? Existing->GetDefinition() : nullptr;
		if (!ExistingDefinition || ExistingDefinition->GetRowName() != Definition->GetRowName()) continue;
		++Before;
		const auto* ExistingEquippable = ExistingDefinition->FindFragment<UTerItemFragment_Equippable>();
		bAllowDuplicates &= ExistingEquippable && ExistingEquippable->bAllowDuplicateRowName;
		if (Pair.Key != EquipmentSlot && Existing != ItemInstance) ++After;
	}
	// Preserve restored violations, but do not let a request increase them. Moves and replacements remain legal.
	if (!bAllowDuplicates && After > 1 && After > Before)
	{
		UE_LOG(LogTer, Warning, TEXT("%s"), *TerEquipmentValidation::Message(TerEquipmentValidation::Path(Definition, TEXT("Equippable.bAllowDuplicateRowName")), TEXT("중복 장착이 허용되지 않음"), Definition->GetRowName().ToString(), TEXT("unique RowName")));
		return false;
	}
	return true;
}

bool UTerEquipmentManagerComponent::ValidateEquipmentPower(const UTerItemInstance* ItemInstance,
	const FTerEquipmentSlot EquipmentSlot, const float NewPowerCost) const
{
	UAbilitySystemComponent* AbilitySystem = TerEquipmentManagerComponentPrivate::GetAbilitySystem(GetOwner());
	if (!AbilitySystem || !AbilitySystem->HasAttributeSetForAttribute(UTerPlayerAttributeSet::GetMaxPowerAttribute()))
	{
		UE_LOG(LogTer, Warning, TEXT("%s"), *TerEquipmentValidation::Message(TerEquipmentValidation::Path(ItemInstance ? ItemInstance->GetDefinition() : nullptr, TEXT("EquipmentManager.ASC.MaxPower")), TEXT("소유자 ASC에 MaxPower AttributeSet이 없음")));
		return false;
	}
	// Exclude the destination and the source's original cell once each, including during a move.
	double RequiredPower = NewPowerCost;
	double ReplacedPower = 0.0;
	for (const auto& Pair : EquipmentInstances)
	{
		if (!Pair.Value)
		{
			continue;
		}
		if (Pair.Key == EquipmentSlot || Pair.Value->GetSourceItemInstance() == ItemInstance)
		{
			ReplacedPower += Pair.Value->GetAppliedPowerCost();
		}
		else
		{
			RequiredPower += Pair.Value->GetAppliedPowerCost();
		}
	}
	// D38: a request that does not increase used power is allowed even above the budget.
	if (NewPowerCost <= ReplacedPower)
	{
		return true;
	}
	const float MaxPower = AbilitySystem->GetNumericAttribute(UTerPlayerAttributeSet::GetMaxPowerAttribute());
	if (!FMath::IsFinite(RequiredPower) || !FMath::IsFinite(MaxPower) || RequiredPower > MaxPower)
	{
		UE_LOG(LogTer, Warning, TEXT("%s"), *TerEquipmentValidation::Message(TerEquipmentValidation::Path(ItemInstance ? ItemInstance->GetDefinition() : nullptr, TEXT("Equippable.EquipmentTable.PowerCost")), TEXT("전력 예산을 만족하지 못함"), LexToString(RequiredPower), TEXT("<= ") + LexToString(MaxPower)));
		return false;
	}
	return true;
}

bool UTerEquipmentManagerComponent::EquipItem(UTerItemInstance* ItemInstance, const FTerEquipmentSlot EquipmentSlot)
{
	ATerPlayerState* PlayerState = Cast<ATerPlayerState>(GetOwner());
	UTerInventoryManagerComponent* Inventory = PlayerState ? PlayerState->GetInventoryManagerComponent() : nullptr;
	if (!IsValid(ItemInstance) || !Inventory || !Inventory->ContainsItem(ItemInstance))
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot equip item '%s': it is not owned by this player's inventory."), *GetNameSafe(ItemInstance));
		return false;
	}
	const UTerItemDefinition* ItemDefinition = ItemInstance->GetDefinition();
	const UTerItemFragment_Equippable* Equippable = ItemDefinition ? ItemDefinition->FindFragment<UTerItemFragment_Equippable>() : nullptr;
	if (GetOwner()->HasAuthority() && IsValidSlot(EquipmentSlot) && Equippable &&
		TerEquipmentSlotCompatibility::CanEquip(Equippable->GetSlotType(*ItemDefinition), EquipmentSlot.SlotType) &&
		GetEquippedItem(EquipmentSlot) == ItemInstance)
	{
		CancelPendingItem(ItemInstance);
		++EquipmentLoadRevisions.FindOrAdd(EquipmentSlot);
		PendingItemDefinitions.Remove(EquipmentSlot);
		PendingItemInstances.Remove(EquipmentSlot);
		CancelEquipmentLoad(EquipmentSlot);
		return true;
	}
	return BeginApplyItem(ItemDefinition, ItemInstance, EquipmentSlot);
}

void UTerEquipmentManagerComponent::CancelPendingItem(UTerItemInstance* ItemInstance)
{
	TArray<FTerEquipmentSlot> Slots;
	for (const auto& Pair : PendingItemInstances)
	{
		if (Pair.Value == ItemInstance)
		{
			Slots.Add(Pair.Key);
		}
	}
	for (const FTerEquipmentSlot Slot : Slots)
	{
		++EquipmentLoadRevisions.FindOrAdd(Slot);
		PendingItemDefinitions.Remove(Slot);
		PendingItemInstances.Remove(Slot);
		CancelEquipmentLoad(Slot);
	}
}

bool UTerEquipmentManagerComponent::UnequipItem(UTerItemInstance* ItemInstance, const FTerEquipmentSlot EquipmentSlot)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !IsValid(ItemInstance) || !EquipmentSlot.IsValid())
	{
		return false;
	}
	const TObjectPtr<UTerItemInstance>* PendingItem = PendingItemInstances.Find(EquipmentSlot);
	const bool bPending = PendingItem && *PendingItem == ItemInstance;
	const bool bCommitted = GetEquippedItem(EquipmentSlot) == ItemInstance;
	if (!bPending && !bCommitted)
	{
		return false;
	}
	if (bCommitted && IsSwapOnlySlot(EquipmentSlot.SlotType))
	{
		UE_LOG(LogTer, Log, TEXT("Unequip refused: %s is swap only (replace it with another item)."), *EquipmentSlot.ToString());
		return false;
	}
	// Only this item's requests are canceled; another item's replacement may still complete.
	CancelPendingItem(ItemInstance);
	if (bCommitted)
	{
		RemoveCommittedEquipment(EquipmentSlot);
	}
	return true;
}

bool UTerEquipmentManagerComponent::RemoveItemEquipment(UTerItemInstance* ItemInstance)
{
	FMutationScope Mutation(*this);
	if (!GetOwner() || !GetOwner()->HasAuthority() || !IsValid(ItemInstance))
	{
		return false;
	}
	CancelPendingItem(ItemInstance);
	TArray<FTerEquipmentSlot> Slots;
	for (const auto& Pair : EquipmentInstances)
	{
		if (Pair.Value && Pair.Value->GetSourceItemInstance() == ItemInstance)
		{
			Slots.Add(Pair.Key);
		}
	}
	for (const FTerEquipmentSlot Slot : Slots)
	{
		RemoveCommittedEquipment(Slot);
	}
	return !ItemInstance->IsEquipped();
}

bool UTerEquipmentManagerComponent::BeginApplyItem(const UTerItemDefinition* ItemDefinition, UTerItemInstance* ItemInstance, const FTerEquipmentSlot EquipmentSlot)
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot apply equipment: EquipmentManagerComponent must run on authority."));
		return false;
	}
	const UTerItemFragment_Equippable* Equippable = ItemDefinition
		? ItemDefinition->FindFragment<UTerItemFragment_Equippable>()
		: nullptr;
	if (!IsValidSlot(EquipmentSlot))
	{
		FString LayoutError;
		if (GetCachedSlotLayoutValidity(LayoutError))
		{
			LayoutError = TerEquipmentValidation::Message(TerEquipmentValidation::Path(ItemDefinition, TEXT("EquipmentManager.Slot")),
				TEXT("장착 칸 종류 또는 칸 번호가 레이아웃에 없음"), EquipmentSlot.ToString());
		}
		UE_LOG(LogTer, Warning, TEXT("%s"), *LayoutError);
		return false;
	}
	if (!Equippable)
	{
		UE_LOG(LogTer, Warning, TEXT("%s"), *TerEquipmentValidation::Message(
			TerEquipmentValidation::Path(ItemDefinition, TEXT("Equippable")), TEXT("Equippable Fragment가 없음")));
		return false;
	}
	const FGameplayTag ItemSlotType = Equippable->GetSlotType(*ItemDefinition);
	if (!FTerEquipmentSlot::IsValidSlotType(ItemSlotType))
	{
		FString Error;
		if (ItemSlotType.IsValid() || Equippable->ResolveRow(*ItemDefinition, Error))
		{
			Error = TerEquipmentValidation::Message(TerEquipmentValidation::Path(ItemDefinition, TEXT("Equippable.EquipmentTable.SlotType")),
				TEXT("슬롯 종류가 비어 있거나 유효하지 않음"), ItemSlotType.ToString());
		}
		UE_LOG(LogTer, Warning, TEXT("%s"), *Error);
		return false;
	}
	if (!TerEquipmentSlotCompatibility::CanEquip(ItemSlotType, EquipmentSlot.SlotType))
	{
		UE_LOG(LogTer, Warning, TEXT("%s"), *TerEquipmentValidation::Message(
			TerEquipmentValidation::Path(ItemDefinition, TEXT("Equippable.EquipmentTable.SlotType")), TEXT("장착 칸과 호환되지 않음"), EquipmentSlot.ToString()));
		return false;
	}
	const FPrimaryAssetId ItemId = ItemDefinition->GetPrimaryAssetId();
	if (!ItemId.IsValid() || !UTerAssetManager::Get().GetPrimaryAssetPath(ItemId).IsValid())
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot apply item '%s': the PrimaryAssetId is not registered."), *GetNameSafe(ItemDefinition));
		return false;
	}
	float PowerCost = 0.0f;
	FString DataError;
	if (!TerEquipmentManagerComponentPrivate::GetPowerCost(*ItemDefinition, PowerCost, DataError))
	{
		UE_LOG(LogTer, Warning, TEXT("%s"), *DataError);
		return false;
	}
	if (!ValidateEquipmentDuplicates(ItemInstance, EquipmentSlot) || !ValidateEquipmentPower(ItemInstance, EquipmentSlot, PowerCost))
	{
		return false;
	}

	CancelPendingItem(ItemInstance);
	uint32& LoadRevision = EquipmentLoadRevisions.FindOrAdd(EquipmentSlot);
	++LoadRevision;
	PendingItemDefinitions.Remove(EquipmentSlot);
	PendingItemInstances.Remove(EquipmentSlot);
	CancelEquipmentLoad(EquipmentSlot);
	PendingItemDefinitions.Add(EquipmentSlot, ItemDefinition);
	PendingItemInstances.Add(EquipmentSlot, ItemInstance);

	const TArray<FName> BundlesToLoad = { FTerBundles::Equipped };
	FAssetManagerLoadParams LoadParams;
	LoadParams.OnComplete = FStreamableDelegateWithHandle::CreateUObject(
		this,
		&ThisClass::HandleItemDefinitionLoaded,
		EquipmentSlot,
		LoadRevision);
	LoadParams.OnCancel = FStreamableDelegateWithHandle::CreateUObject(
		this,
		&ThisClass::HandleItemDefinitionLoadCanceled,
		EquipmentSlot,
		LoadRevision);
	TSharedPtr<FStreamableHandle> LoadHandle = UTerAssetManager::Get().LoadPrimaryAsset(
		ItemId,
		BundlesToLoad,
		MoveTemp(LoadParams));
	if (!PendingItemDefinitions.Contains(EquipmentSlot))
	{
		return GetEquippedItem(EquipmentSlot) == ItemInstance;
	}
	if (LoadHandle.IsValid())
	{
		EquipmentLoadHandles.Add(EquipmentSlot, MoveTemp(LoadHandle));
		return true;
	}
	HandleItemDefinitionLoaded(nullptr, EquipmentSlot, LoadRevision);
	return GetEquippedItem(EquipmentSlot) == ItemInstance;
}

bool UTerEquipmentManagerComponent::ClearEquipment(const FTerEquipmentSlot EquipmentSlot)
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot clear equipment: EquipmentManagerComponent must run on authority."));
		return false;
	}
	if (!IsValidSlot(EquipmentSlot))
	{
		return false;
	}
	if (IsSwapOnlySlot(EquipmentSlot.SlotType) && GetEquippedItem(EquipmentSlot))
	{
		UE_LOG(LogTer, Log, TEXT("Clear refused: %s is swap only (replace it with another item)."), *EquipmentSlot.ToString());
		return false;
	}
	return ClearEquipmentInternal(EquipmentSlot);
}

bool UTerEquipmentManagerComponent::ClearEquipmentInternal(const FTerEquipmentSlot EquipmentSlot)
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return false;
	}
	++EquipmentLoadRevisions.FindOrAdd(EquipmentSlot);
	const bool bHadPendingEquipment = PendingItemDefinitions.Remove(EquipmentSlot) > 0;
	PendingItemInstances.Remove(EquipmentSlot);
	CancelEquipmentLoad(EquipmentSlot);
	const bool bHadEquipment = RemoveCommittedEquipment(EquipmentSlot);
	return bHadEquipment || bHadPendingEquipment;
}

const UTerItemDefinition* UTerEquipmentManagerComponent::GetItemDefinition(const FTerEquipmentSlot EquipmentSlot) const
{
	const UTerEquipmentInstance* Instance = GetEquipmentInstance(EquipmentSlot);
	return Instance ? Instance->GetSourceItemDefinition() : nullptr;
}

FTerBurstModifiers UTerEquipmentManagerComponent::GetBurstModifiers(const int32 BurstNumber) const
{
	FTerBurstModifiers Result;
	if (BurstNumber < 1 || BurstNumber > 4)
	{
		return Result;
	}
	for (const auto& Pair : EquipmentInstances)
	{
		if (Pair.Key.SlotType != TerEquipmentSlotTags::BurstModule || !Pair.Value)
		{
			continue;
		}
		const UTerItemDefinition* Definition = Pair.Value->GetSourceItemDefinition();
		const auto* Fragment = Definition ? Definition->FindFragment<UTerItemFragment_BurstSlotUpgradeModule>() : nullptr;
		if (!Fragment)
		{
			continue;
		}
		FTerBurstModifiers Values;
		FString Error;
		if (!Fragment->GetModifiers(*Definition, Values, Error))
		{
			UE_LOG(LogTer, Warning, TEXT("%s"), *Error);
			continue;
		}
		Result.DamageMultiplier += Values.DamageMultiplier - 1.0f;
		Result.PoiseDamageMultiplier += Values.PoiseDamageMultiplier - 1.0f;
	}
	Result.DamageMultiplier = FMath::Max(0.0f, Result.DamageMultiplier);
	Result.PoiseDamageMultiplier = FMath::Max(0.0f, Result.PoiseDamageMultiplier);
	return Result;
}

const UTerEquipmentInstance* UTerEquipmentManagerComponent::GetEquipmentInstance(const FTerEquipmentSlot EquipmentSlot) const
{
	const TObjectPtr<UTerEquipmentInstance>* Instance = EquipmentInstances.Find(EquipmentSlot);
	return Instance ? *Instance : nullptr;
}

const UTerItemInstance* UTerEquipmentManagerComponent::GetEquippedItem(const FTerEquipmentSlot EquipmentSlot) const
{
	const UTerEquipmentInstance* Instance = GetEquipmentInstance(EquipmentSlot);
	return Instance ? Instance->GetSourceItemInstance() : nullptr;
}

void UTerEquipmentManagerComponent::GetBurstSlotUpgradeModules(TArray<UTerBurstSlotUpgradeModuleData*>& OutModules) const
{
	OutModules.Reset();
	for (const FTerEquipmentSlotLayout& Entry : SlotLayout)
	{
		if (Entry.SlotType != TerEquipmentSlotTags::BurstModule)
		{
			continue;
		}
		for (int32 Index = 0; Index < Entry.SlotCount; ++Index)
		{
			const FTerEquipmentSlot Slot(Entry.SlotType, Index);
			const UTerItemDefinition* Definition = GetItemDefinition(Slot);
			const auto* Fragment = Definition ? Definition->FindFragment<UTerItemFragment_BurstSlotUpgradeModule>() : nullptr;
			if (Fragment && Fragment->Module)
			{
				OutModules.Add(Fragment->Module.Get());
			}
		}
	}
}

FGameplayTagContainer UTerEquipmentManagerComponent::GetRequiredEquipmentActors() const
{
	FGameplayTagContainer Required;
	TArray<UTerBurstSlotUpgradeModuleData*> Modules;
	GetBurstSlotUpgradeModules(Modules);
	for (const UTerBurstSlotUpgradeModuleData* Module : Modules)
	{
		Required.AppendTags(Module->EquipmentActors);
	}
	return Required;
}

void UTerEquipmentManagerComponent::RefreshEquipmentPresentation()
{
	for (const TPair<FTerEquipmentSlot, TObjectPtr<UTerEquipmentInstance>>& Pair : EquipmentInstances)
	{
		if (Pair.Value)
		{
			ApplyEquipmentPresentation(Pair.Key, Pair.Value);
		}
	}
}

void UTerEquipmentManagerComponent::InitializeEquipmentForAvatar(APawn* Avatar)
{
	UAbilitySystemComponent* AbilitySystem = TerEquipmentManagerComponentPrivate::GetAbilitySystem(GetOwner());
	if (!IsValid(Avatar) || !AbilitySystem || AbilitySystem->GetAvatarActor() != Avatar || bEndingEquipment)
	{
		return;
	}
	RefreshEquipmentPresentation();
	if (auto* EquipmentActors = Avatar->FindComponentByClass<UTerEquipmentActorComponent>())
	{
		EquipmentActors->InitializeWithEquipmentManager(this);
	}
	if (!AbilitySystem->IsOwnerActorAuthoritative())
	{
		return;
	}

	// Activation callbacks may change the equipment or the ASC's ability list.
	TArray<FGameplayAbilitySpecHandle> Handles;
	for (const FGameplayAbilitySpec& Spec : AbilitySystem->GetActivatableAbilities())
	{
		if (Spec.Ability && Spec.Ability->IsA<UTerGameplayAbility_EquipmentPassive>() && !Spec.IsActive() && !Spec.PendingRemove)
		{
			Handles.Add(Spec.Handle);
		}
	}
	for (const FGameplayAbilitySpecHandle Handle : Handles)
	{
		if (bEndingEquipment || AbilitySystem->GetAvatarActor() != Avatar)
		{
			return;
		}
		const FGameplayAbilitySpec* Spec = AbilitySystem->FindAbilitySpecFromHandle(Handle);
		if (!Spec || Spec->IsActive() || Spec->PendingRemove)
		{
			continue;
		}
		const auto* Instance = Cast<UTerEquipmentInstance>(Spec->SourceObject.Get());
		auto* Runtime = Cast<UTerEquipmentEffectRuntime>(Spec->SourceObject.Get());
		const bool bEquippedItem = Instance && GetEquipmentInstance(Instance->GetEquipmentSlot()) == Instance;
		const bool bActiveRuntime = Runtime && Runtime->IsActive() && EffectRuntimes.Contains(Runtime);
		if (bEquippedItem || bActiveRuntime)
		{
			AbilitySystem->TryActivateAbility(Handle, false);
		}
	}
}

bool UTerEquipmentManagerComponent::RestoreEquipmentForRecovery(TFunctionRef<void()> RemoveTemporaryPlayerEffects)
{
	UAbilitySystemComponent* AbilitySystem = TerEquipmentManagerComponentPrivate::GetAbilitySystem(GetOwner());
	if (!AbilitySystem || !AbilitySystem->IsOwnerActorAuthoritative() || bEndingEquipment || bRestoringEquipment
		|| MutationDepth || bFlushingChanges)
	{
		return false;
	}
	TGuardValue<bool> RecoveryGuard(bRestoringEquipment, true);
	FMutationScope Mutation(*this);
	const uint32 Revision = EquipmentRevision;
	const TWeakObjectPtr<AActor> Avatar = AbilitySystem->GetAvatarActor();
	const bool bHadAvatar = Avatar.IsValid();
	const auto IsCurrent = [this, AbilitySystem, Revision, Avatar, bHadAvatar]()
	{
		return !bEndingEquipment && EquipmentRevision == Revision && (!bHadAvatar || Avatar.IsValid())
			&& AbilitySystem->GetAvatarActor() == Avatar.Get();
	};

	// Pin all committed item/set runtimes through callbacks, even while they are unregistered.
	bool bEquipmentComplete = true;
	TArray<TStrongObjectPtr<UTerEquipmentEffectRuntime>> Runtimes;
	for (const auto& Pair : EquipmentInstances)
	{
		if (!Pair.Value || !Pair.Value->EffectRuntime)
		{
			UE_LOG(LogTer, Warning, TEXT("Equipment recovery preparation failed: an equipped item has no runtime."));
			return false;
		}
		Runtimes.Emplace(Pair.Value->EffectRuntime.Get());
	}
	for (const auto& Stage : SetRuntimes)
	{
		if (!Stage.Runtime)
		{
			UE_LOG(LogTer, Warning, TEXT("Recovery skips an inactive equipped set stage with no runtime."));
			bEquipmentComplete = false;
			continue;
		}
		Runtimes.Emplace(Stage.Runtime.Get());
	}
	TArray<TArray<FGameplayEffectSpecHandle>> Specs;
	Specs.SetNum(Runtimes.Num());
	for (int32 Index = 0; Index < Runtimes.Num(); ++Index)
	{
		FString Error;
		bool bSkippedPassives = false;
		if (!Runtimes[Index]->BuildRecoverySpecs(*AbilitySystem, Specs[Index], bSkippedPassives, Error))
		{
			UE_LOG(LogTer, Warning, TEXT("Equipment recovery preparation failed: %s"), *Error);
			return false;
		}
		bEquipmentComplete &= !bSkippedPassives;
	}
	const auto AbortRecovery = [this, &Runtimes]()
	{
		for (const auto& Runtime : Runtimes) Runtime->RemoveEquipmentEffects();
		// Old records would make RecalculateSets skip stages whose effects were just removed.
		ClearSetEffects();
		bSetsDirty = true;
		TArray<TStrongObjectPtr<UTerEquipmentInstance>> CurrentItems;
		for (const auto& Pair : EquipmentInstances)
		{
			if (Pair.Value) CurrentItems.Emplace(Pair.Value.Get());
		}
		for (const auto& Item : CurrentItems)
		{
			if (bEndingEquipment) break;
			if (GetEquipmentInstance(Item->GetEquipmentSlot()) != Item.Get() || !Item->EffectRuntime) continue;
			TStrongObjectPtr<UTerEquipmentEffectRuntime> Runtime(Item->EffectRuntime.Get());
			// A callback may have equipped a new item; leave its already-active runtime alone.
			if (Runtime->IsActive()) continue;
			UAbilitySystemComponent* CurrentASC = TerEquipmentManagerComponentPrivate::GetAbilitySystem(GetOwner());
			if (!CurrentASC || !CurrentASC->IsOwnerActorAuthoritative()) break;
			const auto IsStillEquipped = [this, &Item, &Runtime]()
			{
				return !bEndingEquipment && GetEquipmentInstance(Item->GetEquipmentSlot()) == Item.Get()
					&& Item->EffectRuntime == Runtime.Get();
			};
			TArray<FGameplayEffectSpecHandle> RepairSpecs;
			FString Error;
			bool bSkippedPassives = false;
			if (!Runtime->BuildRecoverySpecs(*CurrentASC, RepairSpecs, bSkippedPassives, Error))
			{
				UE_LOG(LogTer, Warning, TEXT("Interrupted recovery could not prepare equipment repair: %s"), *Error);
				continue;
			}
			if (!Runtime->ReapplyRecoveryEffects(CurrentASC, RepairSpecs) || !IsStillEquipped())
			{
				Runtime->RemoveEquipmentEffects();
				UE_LOG(LogTer, Warning, TEXT("Interrupted recovery could not restore equipment '%s'."), *GetNameSafe(Item.Get()));
				continue;
			}
			Runtime->StartEventSubscriptions();
			Runtime->GrantPassiveAbilities();
			if (!IsStillEquipped()) Runtime->RemoveEquipmentEffects();
		}
		// The mutation scope rebuilds sets from current equipment before returning to PlayerState.
		UE_LOG(LogTer, Warning, TEXT("Equipment recovery interrupted or rejected; attempted current equipment repair and queued set rebuild."));
		return false;
	};
	// Passives (appearance, scripts) keep running: revoking them would rebuild body parts and presentation mid-rest.
	for (const auto& Runtime : Runtimes)
	{
		Runtime->RemoveRecoveryEffects();
		if (!IsCurrent()) return AbortRecovery();
	}
	RemoveTemporaryPlayerEffects();
	if (!IsCurrent()) return AbortRecovery();
	for (int32 Index = 0; Index < Runtimes.Num(); ++Index)
	{
		// Do not retain source tags from the temporary effects removed after preparation.
		for (const auto& Spec : Specs[Index]) Spec.Data->RecaptureSourceActorTags();
		if (!Runtimes[Index]->ReapplyRecoveryEffects(AbilitySystem, Specs[Index]) || !IsCurrent())
		{
			return AbortRecovery();
		}
	}
	for (const auto& Runtime : Runtimes) Runtime->StartEventSubscriptions();
	for (const auto& Runtime : Runtimes)
	{
		// Only a runtime that holds no passives yet grants them (nothing is granted twice).
		if (!Runtime->HasGrantedPassiveAbilities()) Runtime->GrantPassiveAbilities();
		if (!Runtime->IsActive() || !IsCurrent()) return AbortRecovery();
	}
	if (APawn* Pawn = Cast<APawn>(Avatar.Get())) InitializeEquipmentForAvatar(Pawn);
	if (!IsCurrent()) return AbortRecovery();
	return bEquipmentComplete;
}

void UTerEquipmentManagerComponent::HandleItemDefinitionLoaded(
	TSharedPtr<FStreamableHandle> LoadHandle,
	const FTerEquipmentSlot EquipmentSlot,
	const uint32 LoadRevision)
{
	(void)LoadHandle;
	const uint32* CurrentRevision = EquipmentLoadRevisions.Find(EquipmentSlot);
	if (!CurrentRevision || *CurrentRevision != LoadRevision)
	{
		return;
	}
	const TObjectPtr<const UTerItemDefinition>* PendingItem = PendingItemDefinitions.Find(EquipmentSlot);
	if (!PendingItem || !*PendingItem)
	{
		ReleaseCompletedEquipmentLoad(EquipmentSlot);
		return;
	}
	UTerItemInstance* PendingItemInstance = nullptr;
	if (const TObjectPtr<UTerItemInstance>* FoundInstance = PendingItemInstances.Find(EquipmentSlot))
	{
		PendingItemInstance = *FoundInstance;
	}
	if (!CommitLoadedItemDefinition(EquipmentSlot, *PendingItem, PendingItemInstance))
	{
		PendingItemDefinitions.Remove(EquipmentSlot);
		PendingItemInstances.Remove(EquipmentSlot);
	}
	ReleaseCompletedEquipmentLoad(EquipmentSlot);
}

void UTerEquipmentManagerComponent::HandleItemDefinitionLoadCanceled(
	TSharedPtr<FStreamableHandle> LoadHandle,
	const FTerEquipmentSlot EquipmentSlot,
	const uint32 LoadRevision)
{
	(void)LoadHandle;
	const uint32* CurrentRevision = EquipmentLoadRevisions.Find(EquipmentSlot);
	if (!CurrentRevision || *CurrentRevision != LoadRevision)
	{
		return;
	}

	PendingItemDefinitions.Remove(EquipmentSlot);
	PendingItemInstances.Remove(EquipmentSlot);
	EquipmentLoadHandles.Remove(EquipmentSlot);
}

bool UTerEquipmentManagerComponent::CommitLoadedItemDefinition(
	const FTerEquipmentSlot EquipmentSlot,
	const UTerItemDefinition* ItemDefinition,
	UTerItemInstance* ItemInstance,
	const bool bValidateLoadout)
{
	FMutationScope Mutation(*this);
	if (bEndingEquipment || !GetOwner() || !GetOwner()->HasAuthority())
	{
		return false;
	}
	{
		const ATerPlayerState* PlayerState = Cast<ATerPlayerState>(GetOwner());
		const UTerInventoryManagerComponent* Inventory = PlayerState ? PlayerState->GetInventoryManagerComponent() : nullptr;
		if (!IsValid(ItemInstance) || !Inventory || !Inventory->ContainsItem(ItemInstance) || ItemInstance->GetDefinition() != ItemDefinition)
		{
			UE_LOG(LogTer, Warning, TEXT("Cannot apply item '%s': its source ItemInstance is no longer in the inventory."), *GetNameSafe(ItemDefinition));
			return false;
		}
	}

	FTerResolvedEquipmentItem Resolved;
	FString DataError;
	if (!ResolveLoadedEquipmentItem(EquipmentSlot, ItemDefinition, Resolved, DataError))
	{
		UE_LOG(LogTer, Warning, TEXT("%s"), *DataError);
		return false;
	}
	const float PowerCost = Resolved.PowerCost;
	if (bValidateLoadout && (!ValidateEquipmentDuplicates(ItemInstance, EquipmentSlot) || !ValidateEquipmentPower(ItemInstance, EquipmentSlot, PowerCost)))
	{
		return false;
	}
	UTerEquipmentInstance* Instance = UTerEquipmentInstance::Create(
		this,
		EquipmentSlot,
		ItemDefinition,
		Resolved,
		ItemInstance);
	if (!Instance)
	{
		return false;
	}
	UAbilitySystemComponent* AbilitySystem = TerEquipmentManagerComponentPrivate::GetAbilitySystem(GetOwner());
	TArray<FGameplayEffectSpecHandle> EffectSpecs;
	if (!AbilitySystem || (Resolved.bHasEffects && !Resolved.EffectSource.BuildEffectSpecs(*AbilitySystem, Instance, EffectSpecs, DataError)))
	{
		if (!AbilitySystem) DataError = TerEquipmentValidation::Message(TerEquipmentValidation::Path(ItemDefinition, TEXT("EquipmentEffects.ASC")), TEXT("소유자 ASC가 없음"));
		UE_LOG(LogTer, Warning, TEXT("%s"), *DataError);
		return false;
	}
	TArray<const UTerItemDefinition*> FinalDefinitions;
	for (const auto& Pair : EquipmentInstances)
		if (Pair.Key != EquipmentSlot && Pair.Value && Pair.Value->GetSourceItemInstance() != ItemInstance)
			FinalDefinitions.Add(Pair.Value->GetSourceItemDefinition());
	FinalDefinitions.Add(ItemDefinition);
	if (!ValidateSetDefinitions(FinalDefinitions, DataError))
	{
		UE_LOG(LogTer, Warning, TEXT("%s"), *DataError);
		return false;
	}
	// Stage reversible, independent stat handles first. A rejected application leaves old equipment intact.
	if (!Instance->ApplyEffects(AbilitySystem, EffectSpecs, Resolved.EffectSource))
	{
		return false;
	}
	// Move the source only when the destination is ready.
	TArray<FTerEquipmentSlot> PreviousSlots;
	for (const auto& Pair : EquipmentInstances)
	{
		if (Pair.Key != EquipmentSlot && Pair.Value && Pair.Value->GetSourceItemInstance() == ItemInstance)
		{
			PreviousSlots.Add(Pair.Key);
		}
	}
	for (const FTerEquipmentSlot PreviousSlot : PreviousSlots)
	{
		RemoveCommittedEquipment(PreviousSlot);
	}
	UTerItemInstance* PreviousItem = const_cast<UTerItemInstance*>(GetEquippedItem(EquipmentSlot));
	RemoveCommittedEquipment(EquipmentSlot, false);
	EquipmentInstances.Add(EquipmentSlot, Instance);
	++EquipmentRevision; bSetsDirty = true;
	PendingItemDefinitions.Remove(EquipmentSlot);
	PendingItemInstances.Remove(EquipmentSlot);
	ItemInstance->SetEquipped(true);
	SetEquipmentSlotTag(Instance, true);
	if (ATerPlayerState* PlayerState = Cast<ATerPlayerState>(GetOwner()))
	{
		PlayerState->SetAttackPresetForSlot(EquipmentSlot, Resolved.AttackMotionPreset);
	}
	ApplyEquipmentPresentation(EquipmentSlot, Instance);
	if (Resolved.bHasEffects)
	{
		Instance->StartEventSubscriptions();
		PendingPassiveGrants.Add(Instance);
	}
	if (EquipmentSlot.SlotType == TerEquipmentSlotTags::BurstModule)
	{
		const auto* Fragment = ItemDefinition->FindFragment<UTerItemFragment_BurstSlotUpgradeModule>();
		const UTerBurstSlotUpgradeModuleData* Module = Fragment ? Fragment->Module.Get() : nullptr;
		UClass* ModuleAbility = Module ? Module->GrantedAbility.Get() : nullptr;
		if (ModuleAbility && ModuleAbility->HasAnyClassFlags(CLASS_Abstract))
		{
			UE_LOG(LogTer, Warning, TEXT("%s"), *TerEquipmentValidation::Message(
				TerEquipmentValidation::Path(ItemDefinition, TEXT("BurstSlotUpgradeModule.Module.GrantedAbility")),
				TEXT("abstract 클래스는 부여하지 않음 — ") + TerEquipmentValidation::Path(Module, TEXT("GrantedAbility")),
				ModuleAbility->GetPathName()));
		}
		else if (ModuleAbility)
		{
			FGameplayAbilitySpec Spec(Module->GrantedAbility, 1, INDEX_NONE, Instance);
			ModuleAbilityHandles.Add(EquipmentSlot, Spec.Handle);
			AbilitySystem->GiveAbility(Spec);
			if (bEndingEquipment || EquipmentInstances.FindRef(EquipmentSlot) != Instance)
			{
				return true;
			}
		}
	}
	BroadcastEquipmentChange(EquipmentSlot, PreviousItem, ItemInstance);
	return true;
}

bool UTerEquipmentManagerComponent::RemoveCommittedEquipment(const FTerEquipmentSlot EquipmentSlot, bool bBroadcastChange)
{
	FMutationScope Mutation(*this);
	TObjectPtr<UTerEquipmentInstance> RemovedInstance;
	if (!EquipmentInstances.RemoveAndCopyValue(EquipmentSlot, RemovedInstance))
	{
		return false;
	}
	++EquipmentRevision; bSetsDirty = true;
	RemoveModuleAbility(EquipmentSlot);
	if (RemovedInstance && RemovedInstance->GetSourceItemInstance())
	{
		RemovedInstance->GetSourceItemInstance()->SetEquipped(false);
	}
	if (RemovedInstance)
	{
		RemovedInstance->RemoveEquipmentEffects();
	}
	SetEquipmentSlotTag(RemovedInstance, false);
	if (ATerPlayerState* PlayerState = Cast<ATerPlayerState>(GetOwner()))
	{
		PlayerState->ClearAttackPresetForSlot(EquipmentSlot);
	}
	if (UTerWeaponPresentationComponent* Presentation = GetCurrentWeaponPresentationComponent())
	{
		Presentation->ClearEquipmentVisual(EquipmentSlot);
	}
	if (bBroadcastChange)
	{
		BroadcastEquipmentChange(EquipmentSlot, RemovedInstance ? RemovedInstance->GetSourceItemInstance() : nullptr, nullptr);
	}
	return true;
}

void UTerEquipmentManagerComponent::RemoveModuleAbility(const FTerEquipmentSlot EquipmentSlot)
{
	FGameplayAbilitySpecHandle Handle;
	if (!ModuleAbilityHandles.RemoveAndCopyValue(EquipmentSlot, Handle))
	{
		return;
	}
	if (UAbilitySystemComponent* AbilitySystem = TerEquipmentManagerComponentPrivate::GetAbilitySystem(GetOwner());
		AbilitySystem && AbilitySystem->IsOwnerActorAuthoritative())
	{
		AbilitySystem->CancelAbilityHandle(Handle);
		AbilitySystem->ClearAbility(Handle);
	}
}

void UTerEquipmentManagerComponent::BroadcastEquipmentChange(FTerEquipmentSlot Slot, UTerItemInstance* PreviousItem, UTerItemInstance* CurrentItem)
{
	if (bEndingEquipment) return;
	auto* Existing = QueuedChanges.FindByPredicate([Slot](const auto& Change) { return Change.Slot == Slot; });
	if (Existing) Existing->CurrentItem = CurrentItem;
	else
	{
		auto& Message = QueuedChanges.AddDefaulted_GetRef();
		Message.PlayerState = Cast<ATerPlayerState>(GetOwner());
		Message.Slot = Slot;
		Message.PreviousItem = PreviousItem;
		Message.CurrentItem = CurrentItem;
	}
	FlushEquipmentChanges();
	if (Slot.SlotType == TerEquipmentSlotTags::BurstModule)
	{
		NotifyEquipmentActorsChanged();
	}
}

bool UTerEquipmentManagerComponent::ApplyEquipmentPresentation(const FTerEquipmentSlot EquipmentSlot, const UTerEquipmentInstance* Instance)
{
	UTerWeaponPresentationComponent* Presentation = GetCurrentWeaponPresentationComponent();
	const UTerItemDefinition* ItemDefinition = Instance ? Instance->GetSourceItemDefinition() : nullptr;
	const UTerItemFragment_WeaponPresentation* WeaponPresentation = ItemDefinition
		? ItemDefinition->FindFragment<UTerItemFragment_WeaponPresentation>()
		: nullptr;
	TSubclassOf<ATerPresentationActor> PresentationActorClass = Instance ? Instance->GetResolvedPresentationActorClass() : nullptr;
	if (!Presentation || !WeaponPresentation || !PresentationActorClass)
	{
		return false;
	}
	const TArray<UTerPresentationTransitionEffect*> TransitionEffects(WeaponPresentation->TransitionEffects);
	return Presentation->SetEquipmentVisual(
		EquipmentSlot,
		PresentationActorClass,
		WeaponPresentation->StowedTargetSocketName,
		WeaponPresentation->StowedTargetTransform,
		WeaponPresentation->FollowSettings,
		WeaponPresentation->FloatingMotionSettings,
		WeaponPresentation->ActionRelativeTransform,
		TransitionEffects);
}

void UTerEquipmentManagerComponent::SetEquipmentSlotTag(UTerEquipmentInstance* EquipmentInstance, const bool bEquipped)
{
	if (!EquipmentInstance)
	{
		return;
	}
	const FGameplayTag EquippedTag = bEquipped
		? GetEquippedTagForSlot(EquipmentInstance->GetEquipmentSlot())
		: EquipmentInstance->AppliedEquippedTag;
	if (!EquippedTag.IsValid())
	{
		return;
	}
	IAbilitySystemInterface* AbilityInterface = Cast<IAbilitySystemInterface>(GetOwner());
	UAbilitySystemComponent* ASC = AbilityInterface ? AbilityInterface->GetAbilitySystemComponent() : nullptr;
	if (ASC)
	{
		if (bEquipped)
		{
			EquipmentInstance->AppliedEquippedTag = EquippedTag;
			ASC->AddLooseGameplayTag(EquippedTag);
		}
		else
		{
			EquipmentInstance->AppliedEquippedTag = FGameplayTag();
			ASC->RemoveLooseGameplayTag(EquippedTag);
		}
	}
}

FGameplayTag UTerEquipmentManagerComponent::GetEquippedTagForSlot(const FTerEquipmentSlot EquipmentSlot) const
{
	if (IsValidSlot(EquipmentSlot))
	{
		for (const FTerEquipmentSlotLayout& Entry : SlotLayout)
		{
			if (Entry.SlotType == EquipmentSlot.SlotType)
			{
				return Entry.EquippedTag;
			}
		}
	}
	return FGameplayTag();
}

void UTerEquipmentManagerComponent::CancelEquipmentLoad(const FTerEquipmentSlot EquipmentSlot)
{
	TSharedPtr<FStreamableHandle> Handle;
	if (EquipmentLoadHandles.RemoveAndCopyValue(EquipmentSlot, Handle))
	{
		if (Handle.IsValid())
		{
			Handle->CancelHandle();
			Handle->ReleaseHandle();
		}
	}
}

void UTerEquipmentManagerComponent::ReleaseCompletedEquipmentLoad(const FTerEquipmentSlot EquipmentSlot)
{
	if (TSharedPtr<FStreamableHandle>* Handle = EquipmentLoadHandles.Find(EquipmentSlot))
	{
		if (Handle->IsValid())
		{
			(*Handle)->ReleaseHandle();
		}
		EquipmentLoadHandles.Remove(EquipmentSlot);
	}
}

UTerWeaponPresentationComponent* UTerEquipmentManagerComponent::GetCurrentWeaponPresentationComponent() const
{
	const APlayerState* PlayerState = Cast<APlayerState>(GetOwner());
	APawn* Pawn = PlayerState ? PlayerState->GetPawn() : nullptr;
	return Pawn ? Pawn->FindComponentByClass<UTerWeaponPresentationComponent>() : nullptr;
}

void UTerEquipmentManagerComponent::BeginPlay()
{
	Super::BeginPlay();
	FString LayoutError;
	if (!GetCachedSlotLayoutValidity(LayoutError))
	{
		UE_LOG(LogTer, Error, TEXT("%s"), *LayoutError);
	}

	UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	if (GetOwner() && GetOwner()->HasAuthority() && GameInstance)
	{
		GameInstance->GetSubsystem<UTerSaveGameSubsystem>()->RegisterSaveSectionParticipant(this);
	}
}

void UTerEquipmentManagerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bEndingEquipment = true;
	TArray<FTerEquipmentSlot> ModuleSlots;
	ModuleAbilityHandles.GenerateKeyArray(ModuleSlots);
	for (const FTerEquipmentSlot Slot : ModuleSlots)
	{
		RemoveModuleAbility(Slot);
	}
	ClearSetEffects();
	if (UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr)
	{
		GameInstance->GetSubsystem<UTerSaveGameSubsystem>()->UnregisterSaveSectionParticipant(this);
	}
	TSet<FTerEquipmentSlot> PendingSlots;
	for (const auto& Pair : PendingItemDefinitions)
	{
		PendingSlots.Add(Pair.Key);
	}
	for (const auto& Pair : PendingItemInstances)
	{
		PendingSlots.Add(Pair.Key);
	}
	for (const auto& Pair : EquipmentLoadHandles)
	{
		PendingSlots.Add(Pair.Key);
	}
	for (const FTerEquipmentSlot Slot : PendingSlots)
	{
		++EquipmentLoadRevisions.FindOrAdd(Slot);
		PendingItemDefinitions.Remove(Slot);
		PendingItemInstances.Remove(Slot);
		CancelEquipmentLoad(Slot);
	}
	DiscardPreparedSaveData();
	// The ASC survives pawn changes, but world teardown must stop gameplay event reactions.
	TArray<TObjectPtr<UTerEquipmentInstance>> EndingInstances;
	EquipmentInstances.GenerateValueArray(EndingInstances);
	for (const auto& Instance : EndingInstances)
		if (Instance) Instance->RemoveEquipmentEffects();
	PendingPassiveGrants.Reset();
	QueuedChanges.Reset();
	Super::EndPlay(EndPlayReason);
}

bool UTerEquipmentManagerComponent::GetCachedSlotLayoutValidity(FString& OutError) const
{
	if (!bSlotLayoutValidated)
	{
		bSlotLayoutValid = ValidateSlotLayout(SlotLayoutError);
		bSlotLayoutValidated = true;
	}
	OutError = SlotLayoutError;
	return bSlotLayoutValid;
}

bool UTerEquipmentManagerComponent::ResolveLoadedEquipmentItem(
	const FTerEquipmentSlot EquipmentSlot, const UTerItemDefinition* ItemDefinition,
	FTerResolvedEquipmentItem& OutResolved, FString& OutError) const
{
	OutResolved = FTerResolvedEquipmentItem();
	OutError.Reset();
	if (!IsValid(ItemDefinition) || !IsValidSlot(EquipmentSlot))
	{
		OutError = TerEquipmentValidation::Message(TerEquipmentValidation::Path(ItemDefinition, TEXT("EquipmentManager.Slot")), TEXT("아이템 또는 장착 칸이 유효하지 않음"));
		return false;
	}
	FTerResolvedEquipmentItem Resolved;
	const auto* Equippable = ItemDefinition->FindFragment<UTerItemFragment_Equippable>();
	if (!Equippable)
	{
		OutError = TerEquipmentValidation::Message(TerEquipmentValidation::Path(ItemDefinition, TEXT("Equippable")), TEXT("Equippable Fragment가 없음"));
		return false;
	}
	const FGameplayTag ItemSlotType = Equippable->GetSlotType(*ItemDefinition);
	if (!FTerEquipmentSlot::IsValidSlotType(ItemSlotType))
	{
		if (ItemSlotType.IsValid() || Equippable->ResolveRow(*ItemDefinition, OutError))
		{
			OutError = TerEquipmentValidation::Message(TerEquipmentValidation::Path(ItemDefinition, TEXT("Equippable.EquipmentTable.SlotType")),
				TEXT("슬롯 종류가 비어 있거나 유효하지 않음"), ItemSlotType.ToString());
		}
		return false;
	}
	if (!TerEquipmentSlotCompatibility::CanEquip(ItemSlotType, EquipmentSlot.SlotType))
	{
		OutError = TerEquipmentValidation::Message(TerEquipmentValidation::Path(ItemDefinition, TEXT("Equippable.EquipmentTable.SlotType")), TEXT("장착 칸과 호환되지 않음"));
		return false;
	}
	const auto* Presentation = ItemDefinition->FindFragment<UTerItemFragment_WeaponPresentation>();
	Resolved.PresentationActorClass = Presentation ? Presentation->PresentationActorClass.Get() : nullptr;
	const auto* Animation = ItemDefinition->FindFragment<UTerItemFragment_AnimationData>();
	Resolved.AttackMotionPreset = Animation ? Animation->AttackMotionPreset.Get() : nullptr;
	Resolved.GuardMotionData = Animation ? Animation->GuardMotionData.Get() : nullptr;
	if ((Presentation && !Resolved.PresentationActorClass) ||
		(Animation && ((!Animation->AttackMotionPreset.IsNull() && !Resolved.AttackMotionPreset) ||
			(!Animation->GuardMotionData.IsNull() && !Resolved.GuardMotionData))))
	{
		OutError = TerEquipmentValidation::Message(TerEquipmentValidation::Path(ItemDefinition, TEXT("ItemDefinition.Equipped")), TEXT("프레젠테이션 또는 애니메이션 데이터가 로드되지 않음"));
		return false;
	}
	if (!Equippable->GetPowerCost(*ItemDefinition, Resolved.PowerCost, OutError)) return false;
	if (const auto* Modifier = ItemDefinition->FindFragment<UTerItemFragment_BurstSlotUpgradeModule>())
	{
		FTerBurstModifiers Values;
		if (!Modifier->GetModifiers(*ItemDefinition, Values, OutError)) return false;
	}
	if (const auto* Effects = ItemDefinition->FindFragment<UTerItemFragment_EquipmentEffects>())
	{
		Resolved.bHasEffects = true;
		if (!Effects->GetEffectSource(*ItemDefinition, Resolved.EffectSource, OutError)) return false;
	}
	if (!TerEquipmentManagerComponentPrivate::ResolveLoadedEquippedAssets(ItemDefinition, OutError, &Resolved.EquippedAssets)) return false;
	OutResolved = MoveTemp(Resolved);
	return true;
}
