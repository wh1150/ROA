#include "Player/Combat/CooperativeAttack/TerCooperativeAttackCheatExtension.h"

#include "Engine/AssetManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Items/Fragment/TerItemFragment_BurstSlotUpgradeModule.h"
#include "Items/Fragment/TerItemFragment_Equippable.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Player/Combat/CooperativeAttack/TerCooperativeAttackModuleData.h"
#include "Player/Component/TerEquipmentManagerComponent.h"
#include "Player/Component/TerInventoryManagerComponent.h"
#include "Player/TerPlayerState.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerCooperativeAttackCheatExtension)

#if !UE_BUILD_SHIPPING
namespace TerCooperativeAttackCheatExtensionPrivate
{
	FAutoConsoleCommandWithWorld TestCoopAttackCommand(
		TEXT("Test-CoopAttack"),
		TEXT("Acquire and equip one combined cooperative attack module in BurstModule[0]. Reuses owned items."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
			UCheatManager* Manager = Controller ? Controller->CheatManager.Get() : nullptr;
			if (auto* Extension = Manager ? Manager->FindCheatManagerExtension<UTerCooperativeAttackCheatExtension>() : nullptr)
			{
				Extension->TestCoopAttack();
			}
			else if (Controller)
			{
				Controller->ClientMessage(TEXT("Test-CoopAttack: cheat extension unavailable. Enable cheats before running this command."));
			}
		}), ECVF_Cheat);
}
#endif

void UTerCooperativeAttackCheatExtension::TestCoopAttack()
{
#if !UE_BUILD_SHIPPING
	APlayerController* Controller = GetPlayerController();
	ATerPlayerState* PlayerState = Controller ? Controller->GetPlayerState<ATerPlayerState>() : nullptr;
	UTerInventoryManagerComponent* Inventory = PlayerState ? PlayerState->GetInventoryManagerComponent() : nullptr;
	UTerEquipmentManagerComponent* Equipment = PlayerState ? PlayerState->GetEquipmentManagerComponent() : nullptr;
	if (!Controller)
	{
		return;
	}
	if (!PlayerState || !PlayerState->HasAuthority() || !Inventory || !Equipment)
	{
		Controller->ClientMessage(TEXT("Test-CoopAttack: requires an authoritative player with inventory and equipment."));
		return;
	}

	const TCHAR* ItemName = TEXT("DA_BurstModule_1_Coop_ThrustTogether");
	const FPrimaryAssetId ItemId(UTerItemDefinition::StaticClass()->GetFName(), FName(ItemName));
	const FSoftObjectPath ItemPath = UAssetManager::Get().GetPrimaryAssetPath(ItemId);
	const auto* Definition = Cast<UTerItemDefinition>(ItemPath.TryLoad());
	const auto* Equippable = Definition ? Definition->FindFragment<UTerItemFragment_Equippable>() : nullptr;
	if (!Equippable)
	{
		Controller->ClientMessage(FString::Printf(TEXT("Test-CoopAttack: cannot load equippable item %s."), ItemName));
		return;
	}
	TArray<UTerItemInstance*> Items = Inventory->GetItemsByDefinition(Definition);
	if (Items.IsEmpty() && Inventory->AddItemDefinition(Definition, 1) == 1)
	{
		Items = Inventory->GetItemsByDefinition(Definition);
	}
	if (Items.IsEmpty())
	{
		Controller->ClientMessage(TEXT("Test-CoopAttack: could not acquire the combined module."));
		return;
	}
	const FTerEquipmentSlot Slot(TerEquipmentSlotTags::BurstModule, 0);
	for (const FTerEquipmentSlotLayout& Entry : Equipment->SlotLayout)
	{
		if (Entry.SlotType != TerEquipmentSlotTags::BurstModule)
		{
			continue;
		}
		for (int32 Index = 1; Index < Entry.SlotCount; ++Index)
		{
			const FTerEquipmentSlot OtherSlot(Entry.SlotType, Index);
			const UTerItemDefinition* OtherDefinition = Equipment->GetItemDefinition(OtherSlot);
			const auto* Fragment = OtherDefinition ? OtherDefinition->FindFragment<UTerItemFragment_BurstSlotUpgradeModule>() : nullptr;
			if (Fragment && Cast<UTerCooperativeAttackModuleData>(Fragment->Module.Get()) && !Equipment->ClearEquipment(OtherSlot))
			{
				Controller->ClientMessage(TEXT("Test-CoopAttack: could not clear another cooperative attack module."));
				return;
			}
		}
	}
	const UTerItemInstance* EquippedItem = Equipment->GetEquippedItem(Slot);
	if (EquippedItem && EquippedItem->GetDefinition() == Definition)
	{
		Controller->ClientMessage(TEXT("Test-CoopAttack: combined module already equipped in BurstModule[0]."));
		return;
	}
	Controller->ClientMessage(Equipment->EquipItem(Items[0], Slot)
		? TEXT("Test-CoopAttack: combined module equip request accepted. Equipment loads asynchronously.")
		: TEXT("Test-CoopAttack: could not equip the combined module in BurstModule[0]."));
#endif
}
