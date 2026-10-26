// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/Component/TerEquipmentManagerComponent.h"
#include "Items/Equipment/TerEquipmentSetDefinition.h"
#include "Items/Equipment/TerEquipmentEffectRuntime.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "AbilitySystem/TerPlayerAttributeSet.h"
#include "AbilitySystem/TerGameplayAbility_EquipmentScript.h"
#include "AbilitySystem/TerGameplayAbility_EquipmentPassive.h"
#include "GameplayAbilitySpec.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"
#include "Items/Equipment/TerEquipmentInstance.h"
#include "Items/Fragment/TerItemFragment_AnimationData.h"
#include "Items/Fragment/TerItemFragment_BurstModifier.h"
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
#include "Save/TerSaveSectionSerialization.h"
#include "TransformMotion/TerPresentationActor.h"
#include "System/TerAssetManager.h"
#include "TerLogChannels.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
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
		if (const UTerItemFragment_EquipmentEffects* Effects = Definition.FindFragment<UTerItemFragment_EquipmentEffects>())
		{
			const FTerEquipmentRow* Row = Effects->GetEquipmentData(Definition, OutError);
			if (!Row)
			{
				return false;
			}
			OutCost = Row->PowerCost;
		}
		return true;
	}
}

#if !UE_BUILD_SHIPPING
namespace TerEquipmentManagerComponentPrivate
{
	ATerPlayerState* GetFirstTerPlayerState(UWorld* World)
	{
		APlayerController* PlayerController = World ? World->GetFirstPlayerController() : nullptr;
		return PlayerController ? PlayerController->GetPlayerState<ATerPlayerState>() : nullptr;
	}

	UTerItemInstance* GetDebugInventoryItem(const TArray<FString>& Args, UWorld* World)
	{
		ATerPlayerState* PlayerState = GetFirstTerPlayerState(World);
		UTerInventoryManagerComponent* Inventory = PlayerState ? PlayerState->GetInventoryManagerComponent() : nullptr;
		if (!Inventory || Args.IsEmpty() || !Args[0].IsNumeric())
		{
			UE_LOG(LogTer, Warning, TEXT("EQUIPMENT DEBUG: expected an InventoryIndex from TerInventoryDump."));
			return nullptr;
		}
		return Inventory->FindItemByIndex(FCString::Atoi(*Args[0]));
	}

	bool ParseDebugEquipmentSlot(const TArray<FString>& Args, FGameplayTag ItemSlotType, FTerEquipmentSlot& OutSlot)
	{
		if (Args.Num() < 1 || Args.Num() > 2)
		{
			return false;
		}
		FString IndexText = Args.Num() > 1 ? Args[1] : TEXT("0");
		FGameplayTag SlotType = ItemSlotType;
		FString TypeText;
		FString ExplicitIndex;
		if (IndexText.Split(TEXT("["), &TypeText, &ExplicitIndex))
		{
			if (TypeText.IsEmpty() || !ExplicitIndex.RemoveFromEnd(TEXT("]")))
			{
				return false;
			}
			if (TypeText.Equals(TEXT("Head"), ESearchCase::IgnoreCase) || TypeText.Equals(TEXT("Torso"), ESearchCase::IgnoreCase) ||
				TypeText.Equals(TEXT("Arm"), ESearchCase::IgnoreCase) || TypeText.Equals(TEXT("Leg"), ESearchCase::IgnoreCase))
			{
				TypeText = TEXT("CharacterModule.") + TypeText;
			}
			else if (TypeText.Len() == 6 && TypeText.StartsWith(TEXT("Burst"), ESearchCase::IgnoreCase) &&
				TypeText[5] >= TEXT('1') && TypeText[5] <= TEXT('4'))
			{
				TypeText = TEXT("BurstModule.") + TypeText.Right(1);
			}
			if (TypeText.RemoveFromStart(TEXT("Ter.Equipment.Slot.")))
			{
				TypeText = TEXT("Ter.Item.Equipment.Slot.") + TypeText;
			}
			if (!TypeText.StartsWith(TEXT("Ter.Item.Equipment.Slot.")))
			{
				TypeText = TEXT("Ter.Item.Equipment.Slot.") + TypeText;
			}
			SlotType = FGameplayTag::RequestGameplayTag(FName(*TypeText), false);
			IndexText = MoveTemp(ExplicitIndex);
		}
		if (IndexText.IsEmpty())
		{
			return false;
		}
		for (const TCHAR Character : IndexText)
		{
			if (!FChar::IsDigit(Character))
			{
				return false;
			}
		}
		int32 SlotIndex = INDEX_NONE;
		if (!LexTryParseString(SlotIndex, *IndexText) || SlotIndex < 0 ||
			!TerEquipmentSlotCompatibility::CanEquip(ItemSlotType, SlotType))
		{
			return false;
		}
		OutSlot = FTerEquipmentSlot(SlotType, SlotIndex);
		return true;
	}

	FAutoConsoleCommandWithWorldAndArgs CCmdTerEquipInventoryItem(
		TEXT("Ter.Debug.EquipInventoryItem"),
		TEXT("Usage: Ter.Debug.EquipInventoryItem <InventoryIndex> [SlotIndex|SlotType[SlotIndex]]. Common items require an explicit physical slot, e.g. Ter.Debug.EquipInventoryItem 4 Head[0] or Burst1[0]. CharacterModule.Head[0], BurstModule.1[0] and full Ter.Item.Equipment.Slot.* tags are also accepted."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ATerPlayerState* PlayerState = GetFirstTerPlayerState(World);
			UTerItemInstance* ItemInstance = GetDebugInventoryItem(Args, World);
			UTerEquipmentManagerComponent* Equipment = PlayerState ? PlayerState->GetEquipmentManagerComponent() : nullptr;
			const UTerItemDefinition* Definition = ItemInstance ? ItemInstance->GetDefinition() : nullptr;
			const UTerItemFragment_Equippable* Equippable = Definition ? Definition->FindFragment<UTerItemFragment_Equippable>() : nullptr;
			FTerEquipmentSlot Slot;
			if (!Equipment || !Equippable || !ParseDebugEquipmentSlot(Args, Equippable->SlotType, Slot))
			{
				UE_LOG(LogTer, Warning, TEXT("EQUIPMENT DEBUG: expected <InventoryIndex> [SlotIndex|SlotType[SlotIndex]] for an equippable item. Common items require Head/Torso/Arm/Leg or Burst1/Burst2/Burst3/Burst4, e.g. Ter.Debug.EquipInventoryItem 4 Burst1[0]."));
				return;
			}
			const bool bAccepted = Equipment->EquipItem(ItemInstance, Slot);
			UE_LOG(LogTer, Log, TEXT("EQUIPMENT DEBUG: equip index %s %s."),
				Args.IsEmpty() ? TEXT("<missing>") : *Args[0], bAccepted ? TEXT("accepted") : TEXT("failed"));
		}));

	FAutoConsoleCommandWithWorldAndArgs CCmdTerUnequipInventoryItem(
		TEXT("Ter.Debug.UnequipInventoryItem"),
		TEXT("Temporarily unequips an inventory item by index. Usage: Ter.Debug.UnequipInventoryItem <InventoryIndex>"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ATerPlayerState* PlayerState = GetFirstTerPlayerState(World);
			UTerItemInstance* ItemInstance = GetDebugInventoryItem(Args, World);
			UTerEquipmentManagerComponent* Equipment = PlayerState ? PlayerState->GetEquipmentManagerComponent() : nullptr;
			const bool bSucceeded = Equipment && ItemInstance && Equipment->RemoveItemEquipment(ItemInstance);
			UE_LOG(LogTer, Log, TEXT("EQUIPMENT DEBUG: unequip index %s %s."),
				Args.IsEmpty() ? TEXT("<missing>") : *Args[0], bSucceeded ? TEXT("succeeded") : TEXT("failed"));
		}));
}
#endif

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
	AddSlot(TerEquipmentSlotTags::BurstModule_1, TerItemTags::Equipment_Equipped_BurstModule_1, NSLOCTEXT("TerEquipmentSlots", "BurstModule_1", "버스트 1"));
	AddSlot(TerEquipmentSlotTags::BurstModule_2, TerItemTags::Equipment_Equipped_BurstModule_2, NSLOCTEXT("TerEquipmentSlots", "BurstModule_2", "버스트 2"));
	AddSlot(TerEquipmentSlotTags::BurstModule_3, TerItemTags::Equipment_Equipped_BurstModule_3, NSLOCTEXT("TerEquipmentSlots", "BurstModule_3", "버스트 3"));
	AddSlot(TerEquipmentSlotTags::BurstModule_4, TerItemTags::Equipment_Equipped_BurstModule_4, NSLOCTEXT("TerEquipmentSlots", "BurstModule_4", "버스트 4"));
}

FTerItemInfoContext UTerEquipmentManagerComponent::GetItemInfoContext() const
{
	FTerItemInfoContext Context;
	for (const FTerEquipmentSlotLayout& Entry : SlotLayout)
	{
		Context.SlotDisplayNames.Add(Entry.SlotType, Entry.DisplayName);
	}
	Context.EquipmentSets = SetSummaries;
	return Context;
}

FText UTerEquipmentManagerComponent::GetSlotDisplayName(FGameplayTag SlotType) const
{
	return GetItemInfoContext().GetSlotDisplayName(SlotType);
}

bool UTerEquipmentManagerComponent::ValidateSlotLayout(FString& OutError) const
{
	TSet<FGameplayTag> SlotTypes;
	for (const FTerEquipmentSlotLayout& Entry : SlotLayout)
	{
		if ((Entry.SlotType == TerEquipmentSlots::Katana.SlotType || Entry.SlotType == TerEquipmentSlots::GreatSword.SlotType) &&
			Entry.SlotCount != 1)
		{
			OutError = TEXT("Katana and GreatSword combat slot types must each have exactly one cell.");
			return false;
		}
		if (TerEquipmentSlots::GetBurstNumber(Entry.SlotType) != 0 && Entry.SlotCount != 1)
		{
			OutError = TEXT("Numbered BurstModule slot types must each have exactly one cell.");
			return false;
		}
		if (!FTerEquipmentSlot::IsValidSlotType(Entry.SlotType) || TerEquipmentSlotCompatibility::IsCommonItemType(Entry.SlotType) || Entry.SlotCount < 1 ||
			SlotTypes.Contains(Entry.SlotType) || !Entry.EquippedTag.IsValid() ||
			Entry.EquippedTag == TerItemTags::Equipment_Equipped ||
			!Entry.EquippedTag.MatchesTag(TerItemTags::Equipment_Equipped))
		{
			OutError = TEXT("Slot layout requires unique slot types, positive counts and child tags of Ter.Item.Equipment.Equipped.");
			return false;
		}
		SlotTypes.Add(Entry.SlotType);
	}
	return true;
}

#if WITH_EDITOR
EDataValidationResult UTerEquipmentManagerComponent::IsDataValid(FDataValidationContext& Context) const
{
	const EDataValidationResult SuperResult = Super::IsDataValid(Context);
	for (const FTerEquipmentSlotLayout& Entry : SlotLayout)
	{
		if (Entry.DisplayName.IsEmpty())
		{
			Context.AddWarning(FText::FromString(FString::Printf(TEXT("Equipment slot layout '%s' has no display name for '%s'; tag text will be displayed."),
				*GetName(), *Entry.SlotType.ToString())));
		}
	}
	FString Error;
	if (!ValidateSlotLayout(Error))
	{
		Context.AddError(FText::FromString(Error));
		return EDataValidationResult::Invalid;
	}
	return SuperResult == EDataValidationResult::Invalid ? SuperResult : EDataValidationResult::Valid;
}
#endif

bool UTerEquipmentManagerComponent::IsValidSlot(const FTerEquipmentSlot EquipmentSlot) const
{
	FString Error;
	if (!EquipmentSlot.IsValid() || !ValidateSlotLayout(Error))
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
		UE_LOG(LogTer, Warning, TEXT("Cannot equip item: duplicate RowName '%s' is not allowed."), *Definition->GetRowName().ToString());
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
		UE_LOG(LogTer, Warning, TEXT("Cannot equip item: owner's ASC has no MaxPower attribute."));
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
		UE_LOG(LogTer, Warning, TEXT("Cannot equip item: required power %.3f exceeds MaxPower %.3f (or budget is invalid)."), RequiredPower, MaxPower);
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
	if (GetOwner()->HasAuthority() && IsValidSlot(EquipmentSlot) && Equippable && TerEquipmentSlotCompatibility::CanEquip(Equippable->SlotType, EquipmentSlot.SlotType) &&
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
	if (!IsValidSlot(EquipmentSlot) || !Equippable || !TerEquipmentSlotCompatibility::CanEquip(Equippable->SlotType, EquipmentSlot.SlotType))
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot equip item '%s' in %s: invalid layout, slot index or incompatible slot type."), *GetNameSafe(ItemDefinition), *EquipmentSlot.ToString());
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
		UE_LOG(LogTer, Warning, TEXT("Cannot equip '%s': %s"), *GetNameSafe(ItemDefinition), *DataError);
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
	if (BurstNumber < 1 || BurstNumber > 4) return Result;
	for (const auto& Pair : EquipmentInstances)
	{
		if (Pair.Key.SlotIndex != 0 || TerEquipmentSlots::GetBurstNumber(Pair.Key.SlotType) != BurstNumber) continue;
		const UTerEquipmentInstance* Equipment = Pair.Value;
		const UTerItemDefinition* Definition = Equipment ? Equipment->GetSourceItemDefinition() : nullptr;
		const auto* Fragment = Definition ? Definition->FindFragment<UTerItemFragment_BurstModifier>() : nullptr;
		if (Fragment)
		{
			FString Error;
			if (!Fragment->GetModifiers(*Definition, Result, Error))
			{
				UE_LOG(LogTer, Warning, TEXT("Burst %d modifier '%s': %s"), BurstNumber, *GetNameSafe(Definition), *Error);
			}
		}
		break;
	}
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

UTerBurstSlotUpgradeModuleData* UTerEquipmentManagerComponent::GetBurstSlotUpgradeModule(const int32 BurstNumber) const
{
	if (BurstNumber < 1 || BurstNumber > 4) return nullptr;
	for (const auto& Pair : EquipmentInstances)
	{
		if (Pair.Key.SlotIndex != 0 || TerEquipmentSlots::GetBurstNumber(Pair.Key.SlotType) != BurstNumber) continue;
		const UTerItemDefinition* Definition = Pair.Value ? Pair.Value->GetSourceItemDefinition() : nullptr;
		const auto* Fragment = Definition ? Definition->FindFragment<UTerItemFragment_BurstSlotUpgradeModule>() : nullptr;
		return Fragment ? Fragment->Module.Get() : nullptr;
	}
	return nullptr;
}

FGameplayTagContainer UTerEquipmentManagerComponent::GetRequiredEquipmentActors() const
{
	FGameplayTagContainer Required;
	for (int32 BurstNumber = 1; BurstNumber <= 4; ++BurstNumber)
	{
		if (const UTerBurstSlotUpgradeModuleData* Module = GetBurstSlotUpgradeModule(BurstNumber))
		{
			Required.AppendTags(Module->EquipmentActors);
		}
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

	const UTerItemFragment_Equippable* Equippable = ItemDefinition
		? ItemDefinition->FindFragment<UTerItemFragment_Equippable>()
		: nullptr;
	const UTerItemFragment_WeaponPresentation* WeaponPresentation = ItemDefinition
		? ItemDefinition->FindFragment<UTerItemFragment_WeaponPresentation>()
		: nullptr;
	TSubclassOf<ATerPresentationActor> PresentationActorClass = WeaponPresentation ? WeaponPresentation->PresentationActorClass.Get() : nullptr;
	const UTerItemFragment_AnimationData* AnimationData = ItemDefinition
		? ItemDefinition->FindFragment<UTerItemFragment_AnimationData>()
		: nullptr;
	const UTerAttackMotionPreset* AttackMotionPreset = AnimationData ? AnimationData->AttackMotionPreset.Get() : nullptr;
	const bool bAnimationLoadFailed = AnimationData && ((!AnimationData->AttackMotionPreset.IsNull() && !AttackMotionPreset) ||
		(!AnimationData->GuardMotionData.IsNull() && !AnimationData->GuardMotionData.Get()));
	if (!IsValidSlot(EquipmentSlot) || !Equippable || !TerEquipmentSlotCompatibility::CanEquip(Equippable->SlotType, EquipmentSlot.SlotType) ||
		(WeaponPresentation && !PresentationActorClass) || bAnimationLoadFailed)
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot apply item '%s': Equipped bundle did not resolve equipment and weapon presentation data."), *GetNameSafe(ItemDefinition));
		return false;
	}
	float PowerCost = 0.0f;
	FString DataError;
	if (!TerEquipmentManagerComponentPrivate::GetPowerCost(*ItemDefinition, PowerCost, DataError))
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot apply '%s': %s"), *GetNameSafe(ItemDefinition), *DataError);
		return false;
	}
	if (bValidateLoadout && (!ValidateEquipmentDuplicates(ItemInstance, EquipmentSlot) || !ValidateEquipmentPower(ItemInstance, EquipmentSlot, PowerCost)))
	{
		return false;
	}
	UTerEquipmentInstance* Instance = UTerEquipmentInstance::Create(
		this,
		EquipmentSlot,
		ItemDefinition,
		PresentationActorClass,
		ItemInstance);
	if (!Instance)
	{
		return false;
	}
	Instance->AppliedPowerCost = PowerCost;
	const UTerItemFragment_EquipmentEffects* Effects = ItemDefinition->FindFragment<UTerItemFragment_EquipmentEffects>();
	UAbilitySystemComponent* AbilitySystem = TerEquipmentManagerComponentPrivate::GetAbilitySystem(GetOwner());
	TArray<FGameplayEffectSpecHandle> EffectSpecs;
	if (!AbilitySystem || (Effects && !Effects->BuildEffectSpecs(*AbilitySystem, *ItemDefinition, Instance, EffectSpecs, DataError)))
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot prepare effects for '%s': %s"), *GetNameSafe(ItemDefinition), *DataError);
		return false;
	}
	TArray<const UTerItemDefinition*> FinalDefinitions;
	for (const auto& Pair : EquipmentInstances)
		if (Pair.Key != EquipmentSlot && Pair.Value && Pair.Value->GetSourceItemInstance() != ItemInstance)
			FinalDefinitions.Add(Pair.Value->GetSourceItemDefinition());
	FinalDefinitions.Add(ItemDefinition);
	if (!ValidateSetDefinitions(FinalDefinitions, DataError))
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot prepare equipment sets: %s"), *DataError);
		return false;
	}
	// Stage reversible, independent stat handles first. A rejected application leaves old equipment intact.
	if (!Instance->ApplyEffects(AbilitySystem, EffectSpecs))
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
		PlayerState->SetAttackPresetForSlot(EquipmentSlot, AttackMotionPreset);
	}
	ApplyEquipmentPresentation(EquipmentSlot, Instance);
	if (Effects)
	{
		Instance->StartEventSubscriptions(*Effects);
		PendingPassiveGrants.Add(Instance);
	}
	if (TerEquipmentSlots::GetBurstNumber(EquipmentSlot.SlotType) != 0)
	{
		const auto* Fragment = ItemDefinition->FindFragment<UTerItemFragment_BurstSlotUpgradeModule>();
		const UTerBurstSlotUpgradeModuleData* Module = Fragment ? Fragment->Module.Get() : nullptr;
		if (Module && Module->GrantedAbility)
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
	if (TerEquipmentSlots::GetBurstNumber(Slot.SlotType) != 0)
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

FName UTerEquipmentManagerComponent::GetSaveCategory() const
{
	return FName(TEXT("Items"));
}

FName UTerEquipmentManagerComponent::GetSaveSectionName() const
{
	return FName(TEXT("Equipment"));
}

int32 UTerEquipmentManagerComponent::GetSaveSectionVersion() const
{
	return 2;
}

int32 UTerEquipmentManagerComponent::GetSaveLoadPriority() const
{
	return 200;
}

bool UTerEquipmentManagerComponent::MigrateSaveData(const int32 FromVersion, FString& InOutDataJson, FString& OutError)
{
	if (FromVersion != 1)
	{
		OutError = FString::Printf(TEXT("Unsupported equipment migration from version %d."), FromVersion);
		return false;
	}
	TSharedPtr<FJsonObject> Data;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(InOutDataJson);
	if (!FJsonSerializer::Deserialize(Reader, Data) || !Data.IsValid())
	{
		OutError = TEXT("Invalid v1 equipment JSON.");
		return false;
	}
	const TArray<TSharedPtr<FJsonValue>>* Entries = nullptr;
	if (!Data->TryGetArrayField(TEXT("entries"), Entries) && !Data->TryGetArrayField(TEXT("Entries"), Entries))
	{
		OutError = TEXT("v1 equipment entries are missing.");
		return false;
	}
	FTerEquipmentSaveData Migrated;
	for (const TSharedPtr<FJsonValue>& Value : *Entries)
	{
		const TSharedPtr<FJsonObject>* Entry = nullptr;
		if (!Value.IsValid() || !Value->TryGetObject(Entry) || !Entry || !Entry->IsValid())
		{
			OutError = TEXT("Invalid v1 equipment entry.");
			return false;
		}
		FString SlotName;
		FString InstanceId;
		if ((!(*Entry)->TryGetStringField(TEXT("slot"), SlotName) && !(*Entry)->TryGetStringField(TEXT("Slot"), SlotName)) ||
			(!(*Entry)->TryGetStringField(TEXT("instanceId"), InstanceId) && !(*Entry)->TryGetStringField(TEXT("InstanceId"), InstanceId)))
		{
			OutError = TEXT("v1 equipment Slot or InstanceId is missing.");
			return false;
		}
		const FTerEquipmentSlot Slot = SlotName == TEXT("Katana") ? TerEquipmentSlots::Katana :
			SlotName == TEXT("GreatSword") ? TerEquipmentSlots::GreatSword : FTerEquipmentSlot();
		if (!Slot.IsValid())
		{
			OutError = FString::Printf(TEXT("Unknown v1 equipment slot '%s'."), *SlotName);
			return false;
		}
		FTerEquipmentSaveEntry& NewEntry = Migrated.Entries.AddDefaulted_GetRef();
		NewEntry.SlotType = Slot.SlotType.ToString();
		NewEntry.SlotIndex = Slot.SlotIndex;
		NewEntry.InstanceId = InstanceId;
	}
	return FTerSaveSectionSerialization::StructToJson(FTerEquipmentSaveData::StaticStruct(), &Migrated, InOutDataJson, OutError);
}

bool UTerEquipmentManagerComponent::CaptureSaveData(FString& OutDataJson, FString& OutError) const
{
	FTerEquipmentSaveData SaveData;
	SaveData.Entries.Reserve(EquipmentInstances.Num());
	TSet<FGuid> InstanceIds;
	for (const TPair<FTerEquipmentSlot, TObjectPtr<UTerEquipmentInstance>>& Pair : EquipmentInstances)
	{
		const UTerItemInstance* ItemInstance = Pair.Value ? Pair.Value->GetSourceItemInstance() : nullptr;
		if (!ItemInstance || !ItemInstance->GetInstanceId().IsValid() || !IsValidSlot(Pair.Key) ||
			InstanceIds.Contains(ItemInstance->GetInstanceId()))
		{
			OutError = FString::Printf(TEXT("Committed equipment in slot %s is invalid."), *Pair.Key.ToString());
			return false;
		}
		InstanceIds.Add(ItemInstance->GetInstanceId());
		FTerEquipmentSaveEntry& SaveEntry = SaveData.Entries.AddDefaulted_GetRef();
		SaveEntry.SlotType = Pair.Key.SlotType.ToString();
		SaveEntry.SlotIndex = Pair.Key.SlotIndex;
		SaveEntry.InstanceId = ItemInstance->GetInstanceId().ToString(EGuidFormats::DigitsWithHyphens);
	}
	SaveData.Entries.Sort([](const FTerEquipmentSaveEntry& Left, const FTerEquipmentSaveEntry& Right)
	{
		return Left.SlotType == Right.SlotType ? Left.SlotIndex < Right.SlotIndex : Left.SlotType < Right.SlotType;
	});
	return FTerSaveSectionSerialization::StructToJson(FTerEquipmentSaveData::StaticStruct(), &SaveData, OutDataJson, OutError);
}

bool UTerEquipmentManagerComponent::CollectSaveAssets(const FString& DataJson, const bool bResetToDefault,
	const FTerSaveAssetCollectionContext& Context, FTerSaveAssetRequests& OutRequests, FString& OutError) const
{
	if (!ValidateSlotLayout(OutError)) return false;
	if (bResetToDefault) return true;
	FTerEquipmentSaveData SaveData;
	if (!FTerSaveSectionSerialization::JsonToStruct(DataJson, FTerEquipmentSaveData::StaticStruct(), &SaveData, OutError)) return false;
	if (SaveData.Entries.IsEmpty()) return true;

	const FTerSaveSectionDataView* Inventory = Context.FindSection(TEXT("Items"), TEXT("Inventory"));
	if (!Inventory || Inventory->bResetToDefault || !Inventory->DataJson)
	{
		OutError = TEXT("Equipped items require the saved Inventory section.");
		return false;
	}
	FTerInventorySaveData InventoryData;
	if (!FTerSaveSectionSerialization::JsonToStruct(*Inventory->DataJson, FTerInventorySaveData::StaticStruct(), &InventoryData, OutError)) return false;
	TMap<FGuid, FPrimaryAssetId> DefinitionsByInstance;
	for (const FTerInventorySaveEntry& Entry : InventoryData.Entries)
	{
		FGuid InstanceId;
		if (!FGuid::Parse(Entry.InstanceId, InstanceId) || !InstanceId.IsValid() || DefinitionsByInstance.Contains(InstanceId))
		{
			OutError = TEXT("Saved Inventory contains an invalid or duplicate InstanceId.");
			return false;
		}
		DefinitionsByInstance.Add(InstanceId, FPrimaryAssetId::FromString(Entry.PrimaryAssetId));
	}
	for (const FTerEquipmentSaveEntry& Entry : SaveData.Entries)
	{
		FGameplayTag SlotTag;
		SlotTag.FromExportString(Entry.SlotType);
		if (!IsValidSlot(FTerEquipmentSlot(SlotTag, Entry.SlotIndex))) continue;
		FGuid InstanceId;
		const FPrimaryAssetId* DefinitionId = FGuid::Parse(Entry.InstanceId, InstanceId) ? DefinitionsByInstance.Find(InstanceId) : nullptr;
		if (!DefinitionId || !DefinitionId->IsValid()
			|| !UTerAssetManager::Get().GetPrimaryAssetLoadList(OutRequests.RequiredPaths, *DefinitionId, { FTerBundles::Equipped }, false))
		{
			OutError = FString::Printf(TEXT("Equipped InstanceId '%s' has no registered saved Inventory definition."), *Entry.InstanceId);
			return false;
		}
	}
	return true;
}

bool UTerEquipmentManagerComponent::PrepareSaveData(const FString& DataJson, const bool bResetToDefault, FString& OutError)
{
	DiscardPreparedSaveData();
	bHasPreparedSaveData = true;
	if (!ValidateSlotLayout(OutError)) return false;
	if (bResetToDefault) return true;
	FTerEquipmentSaveData SaveData;
	if (!FTerSaveSectionSerialization::JsonToStruct(DataJson, FTerEquipmentSaveData::StaticStruct(), &SaveData, OutError)) return false;
	TSet<FString> Slots;
	TSet<FGuid> ItemInstanceIds;
	for (int32 EntryArrayIndex = 0; EntryArrayIndex < SaveData.Entries.Num(); ++EntryArrayIndex)
	{
		const FTerEquipmentSaveEntry& SaveEntry = SaveData.Entries[EntryArrayIndex];
		FGuid InstanceId;
		if (!FGuid::Parse(SaveEntry.InstanceId, InstanceId) || !InstanceId.IsValid() ||
			SaveEntry.SlotIndex < 0 ||
			(!SaveEntry.SlotType.StartsWith(TEXT("Ter.Item.Equipment.Slot.")) &&
			 !SaveEntry.SlotType.StartsWith(TEXT("Ter.Equipment.Slot."))) ||
			ItemInstanceIds.Contains(InstanceId))
		{
			OutError = FString::Printf(TEXT("Entries[%d] has malformed or duplicate slot/InstanceId."), EntryArrayIndex);
			return false;
		}
		FGameplayTag SlotTag;
		SlotTag.FromExportString(SaveEntry.SlotType);
		const FTerEquipmentSlot Slot(SlotTag, SaveEntry.SlotIndex);
		const FString SlotKey = SlotTag.IsValid() ? Slot.ToString() : FString::Printf(TEXT("%s[%d]"), *SaveEntry.SlotType, SaveEntry.SlotIndex);
		if (Slots.Contains(SlotKey))
		{
			OutError = FString::Printf(TEXT("Entries[%d].Slot is duplicated after tag import."), EntryArrayIndex);
			return false;
		}
		if (TerEquipmentSlotCompatibility::IsCommonItemType(SlotTag))
		{
			OutError = TEXT("Common is an item type, not a saved equipment slot.");
			return false;
		}
		Slots.Add(SlotKey);
		ItemInstanceIds.Add(InstanceId);
		if (!IsValidSlot(Slot))
		{
			UE_LOG(LogTer, Warning, TEXT("Skipping saved equipment slot '%s': cell/type is absent from the current layout; item '%s' remains unequipped in Inventory."),
				*SlotKey, *SaveEntry.InstanceId);
			continue;
		}
		FPreparedEquipmentEntry& PreparedEntry = PreparedEquipmentEntries.AddDefaulted_GetRef();
		PreparedEntry.EquipmentSlot = Slot;
		PreparedEntry.ItemInstanceId = InstanceId;
	}
	return true;
}

bool UTerEquipmentManagerComponent::ValidatePreparedSaveData(FString& OutError) const
{
	if (!bHasPreparedSaveData)
	{
		OutError = TEXT("Equipment data was not prepared.");
		return false;
	}

	const ATerPlayerState* PlayerState = Cast<ATerPlayerState>(GetOwner());
	const UTerInventoryManagerComponent* Inventory = PlayerState ? PlayerState->GetInventoryManagerComponent() : nullptr;
	if (!Inventory)
	{
		OutError = TEXT("The owning InventoryManagerComponent is unavailable.");
		return false;
	}

	for (FPreparedEquipmentEntry& PreparedEntry : PreparedEquipmentEntries)
	{
		PreparedEntry.ItemDefinition = Inventory->FindPreparedItemDefinitionByInstanceId(PreparedEntry.ItemInstanceId);
		if (!PreparedEntry.ItemDefinition)
		{
			OutError = FString::Printf(TEXT("ItemInstanceId '%s' is not present in the prepared inventory."), *PreparedEntry.ItemInstanceId.ToString());
			return false;
		}

		if (!ResolveEquippedItemForSaveLoad(PreparedEntry.EquipmentSlot, PreparedEntry.ItemDefinition, OutError))
		{
			return false;
		}
	}

	TArray<const UTerItemDefinition*> Definitions;
	for (const auto& Entry : PreparedEquipmentEntries) Definitions.Add(Entry.ItemDefinition);
	return ValidateSetDefinitions(Definitions, OutError);
}

void UTerEquipmentManagerComponent::ApplyPreparedSaveData()
{
	FMutationScope Mutation(*this);
	check(bHasPreparedSaveData);
	ClearSetEffects();
	ResetEquipmentForSaveLoad();

	ATerPlayerState* PlayerState = Cast<ATerPlayerState>(GetOwner());
	UTerInventoryManagerComponent* Inventory = PlayerState ? PlayerState->GetInventoryManagerComponent() : nullptr;
	check(Inventory);
	for (const FPreparedEquipmentEntry& PreparedEntry : PreparedEquipmentEntries)
	{
		UTerItemInstance* ItemInstance = Inventory->FindItemByInstanceId(PreparedEntry.ItemInstanceId);
		check(ItemInstance && ItemInstance->GetDefinition() == PreparedEntry.ItemDefinition);
		// Restore preserves existing MaxPower/duplicate violations; normal requests may not increase them.
		const bool bCommitted = CommitLoadedItemDefinition(PreparedEntry.EquipmentSlot, PreparedEntry.ItemDefinition, ItemInstance, false);
		checkf(bCommitted, TEXT("Validated equipment failed to apply for slot %s."), *PreparedEntry.EquipmentSlot.ToString());
	}
}

void UTerEquipmentManagerComponent::DiscardPreparedSaveData()
{
	PreparedEquipmentEntries.Reset();
	bHasPreparedSaveData = false;
}

bool UTerEquipmentManagerComponent::ResolveEquippedItemForSaveLoad(
	const FTerEquipmentSlot EquipmentSlot,
	const UTerItemDefinition* ItemDefinition,
	FString& OutError) const
{
	if (!ItemDefinition || ItemDefinition->GetPrimaryAssetId().IsValid() == false)
	{
		OutError = TEXT("The prepared inventory item has no valid ItemDefinition.");
		return false;
	}
	if (!UTerEquipmentInstance::TryResolveLoadedEquippedAssets(ItemDefinition, OutError))
	{
		return false;
	}

	const UTerItemFragment_Equippable* Equippable = ItemDefinition->FindFragment<UTerItemFragment_Equippable>();
	const UTerItemFragment_WeaponPresentation* WeaponPresentation = ItemDefinition->FindFragment<UTerItemFragment_WeaponPresentation>();
	TSubclassOf<ATerPresentationActor> PresentationActorClass = WeaponPresentation ? WeaponPresentation->PresentationActorClass.Get() : nullptr;
	const UTerItemFragment_AnimationData* AnimationData = ItemDefinition->FindFragment<UTerItemFragment_AnimationData>();
	const bool bAnimationLoadFailed = AnimationData &&
		((!AnimationData->AttackMotionPreset.IsNull() && !AnimationData->AttackMotionPreset.Get()) ||
		(!AnimationData->GuardMotionData.IsNull() && !AnimationData->GuardMotionData.Get()));
	if (!IsValidSlot(EquipmentSlot) || !Equippable || !TerEquipmentSlotCompatibility::CanEquip(Equippable->SlotType, EquipmentSlot.SlotType) || (WeaponPresentation && !PresentationActorClass) || bAnimationLoadFailed)
	{
		OutError = FString::Printf(TEXT("Item '%s' could not resolve its Equipped bundle for slot %s."),
			*GetNameSafe(ItemDefinition), *EquipmentSlot.ToString());
		return false;
	}
	UAbilitySystemComponent* AbilitySystem = TerEquipmentManagerComponentPrivate::GetAbilitySystem(GetOwner());
	if (!AbilitySystem)
	{
		OutError = TEXT("The owning equipment ASC is unavailable.");
		return false;
	}
	if (const UTerItemFragment_EquipmentEffects* Effects = ItemDefinition->FindFragment<UTerItemFragment_EquipmentEffects>())
	{
		TArray<FGameplayEffectSpecHandle> Specs;
		if (!Effects->BuildEffectSpecs(*AbilitySystem, *ItemDefinition, nullptr, Specs, OutError))
		{
			return false;
		}
	}

	return true;
}

void UTerEquipmentManagerComponent::ResetEquipmentForSaveLoad()
{
	FMutationScope Mutation(*this);
	TSet<FTerEquipmentSlot> Slots;
	for (const TPair<FTerEquipmentSlot, TObjectPtr<UTerEquipmentInstance>>& Pair : EquipmentInstances)
	{
		Slots.Add(Pair.Key);
	}
	for (const TPair<FTerEquipmentSlot, TObjectPtr<const UTerItemDefinition>>& Pair : PendingItemDefinitions)
	{
		Slots.Add(Pair.Key);
	}
	for (const FTerEquipmentSlot EquipmentSlot : Slots)
	{
		ClearEquipmentInternal(EquipmentSlot);
	}
}
