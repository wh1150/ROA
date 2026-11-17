#include "Player/Combat/SwordWave/TerSwordWaveCheatExtension.h"

#include "Engine/AssetManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Items/Fragment/TerItemFragment_BurstSlotUpgradeModule.h"
#include "Items/Fragment/TerItemFragment_Equippable.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Player/Combat/SwordWave/TerSwordWaveModuleData.h"
#include "Player/Component/TerEquipmentManagerComponent.h"
#include "Player/Component/TerInventoryManagerComponent.h"
#include "Player/TerPlayerState.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerSwordWaveCheatExtension)

#if !UE_BUILD_SHIPPING
namespace TerSwordWaveCheatExtensionPrivate
{
	FAutoConsoleCommandWithWorld TestSwordWaveCommand(
		TEXT("Test-SwordWave"),
		TEXT("Acquire and equip the four sword wave modules in Burst1[0] through Burst4[0]. Reuses owned items."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
			UCheatManager* Manager = Controller ? Controller->CheatManager.Get() : nullptr;
			if (auto* Extension = Manager ? Manager->FindCheatManagerExtension<UTerSwordWaveCheatExtension>() : nullptr)
			{
				Extension->TestSwordWave();
			}
			else if (Controller)
			{
				Controller->ClientMessage(TEXT("Test-SwordWave: cheat extension unavailable. Enable cheats before running this command."));
			}
		}), ECVF_Cheat);
}
#endif

void UTerSwordWaveCheatExtension::TestSwordWave()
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
		Controller->ClientMessage(TEXT("Test-SwordWave: requires an authoritative player with inventory and equipment."));
		return;
	}

	const TCHAR* ItemNames[] = {
		TEXT("DA_BurstModule_1_SwordWave"),
		TEXT("DA_BurstModule_2_SwordWave"),
		TEXT("DA_BurstModule_3_SwordWave"),
		TEXT("DA_BurstModule_4_SwordWave")
	};
	int32 AcceptedCount = 0;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(ItemNames); ++Index)
	{
		const TCHAR* ItemName = ItemNames[Index];
		const FPrimaryAssetId ItemId(UTerItemDefinition::StaticClass()->GetFName(), FName(ItemName));
		const FSoftObjectPath ItemPath = UAssetManager::Get().GetPrimaryAssetPath(ItemId);
		const auto* Definition = Cast<UTerItemDefinition>(ItemPath.TryLoad());
		const auto* Equippable = Definition ? Definition->FindFragment<UTerItemFragment_Equippable>() : nullptr;
		const auto* Fragment = Definition ? Definition->FindFragment<UTerItemFragment_BurstSlotUpgradeModule>() : nullptr;
		const FGameplayTag SlotType = Equippable ? Equippable->GetSlotType(*Definition) : FGameplayTag();
		if (!Equippable || TerEquipmentSlots::GetBurstNumber(SlotType) != Index + 1 ||
			!Fragment || !Cast<UTerSwordWaveModuleData>(Fragment->Module.Get()))
		{
			Controller->ClientMessage(FString::Printf(TEXT("Test-SwordWave: %s must be a registered BurstModule.%d item with a Sword Wave Module."), ItemName, Index + 1));
			continue;
		}
		const FTerEquipmentSlot Slot(SlotType);
		const UTerItemInstance* EquippedItem = Equipment->GetEquippedItem(Slot);
		if (EquippedItem && EquippedItem->GetDefinition() == Definition)
		{
			++AcceptedCount;
			continue;
		}
		TArray<UTerItemInstance*> Items = Inventory->GetItemsByDefinition(Definition);
		if (Items.IsEmpty() && Inventory->AddItemDefinition(Definition, 1) == 1)
		{
			Items = Inventory->GetItemsByDefinition(Definition);
		}
		if (Items.IsEmpty() || !Equipment->EquipItem(Items[0], Slot))
		{
			Controller->ClientMessage(FString::Printf(TEXT("Test-SwordWave: could not acquire/equip %s in %s."), ItemName, *Slot.ToString()));
			continue;
		}
		++AcceptedCount;
	}
	Controller->ClientMessage(FString::Printf(
		TEXT("Test-SwordWave: %d/4 slots already equipped or equip requests accepted. Equipment loads asynchronously."), AcceptedCount));
#endif
}
