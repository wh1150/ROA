#include "Player/Combat/CooperativeAttack/TerCooperativeAttackCheatExtension.h"

#include "Engine/AssetManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Items/Fragment/TerItemFragment_Equippable.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "Player/Component/TerEquipmentManagerComponent.h"
#include "Player/Component/TerInventoryManagerComponent.h"
#include "Player/TerPlayerState.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerCooperativeAttackCheatExtension)

#if !UE_BUILD_SHIPPING
namespace TerCooperativeAttackCheatExtensionPrivate
{
	FAutoConsoleCommandWithWorld TestCoopAttackCommand(
		TEXT("Test-CoopAttack"),
		TEXT("Acquire and equip the four cooperative attack modules in Burst1[0] through Burst4[0]. Reuses owned items."),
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

	const TCHAR* ItemNames[] = {
		TEXT("DA_BurstModule_1_Coop_ThrustTogether"),
		TEXT("DA_BurstModule_2_Coop_BodyOrbit"),
		TEXT("DA_BurstModule_3_Coop_FlurrySlash"),
		TEXT("DA_BurstModule_4_Coop_PinRainDense")
	};
	int32 AcceptedCount = 0;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(ItemNames); ++Index)
	{
		const TCHAR* ItemName = ItemNames[Index];
		const FPrimaryAssetId ItemId(UTerItemDefinition::StaticClass()->GetFName(), FName(ItemName));
		const FSoftObjectPath ItemPath = UAssetManager::Get().GetPrimaryAssetPath(ItemId);
		const auto* Definition = Cast<UTerItemDefinition>(ItemPath.TryLoad());
		const auto* Equippable = Definition ? Definition->FindFragment<UTerItemFragment_Equippable>() : nullptr;
		if (!Equippable)
		{
			Controller->ClientMessage(FString::Printf(TEXT("Test-CoopAttack: cannot load equippable item %s."), ItemName));
			continue;
		}
		const FTerEquipmentSlot Slot(TerEquipmentSlotTags::BurstModule, Index);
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
			Controller->ClientMessage(FString::Printf(TEXT("Test-CoopAttack: could not acquire/equip %s in %s."), ItemName, *Slot.ToString()));
			continue;
		}
		++AcceptedCount;
	}
	Controller->ClientMessage(FString::Printf(
		TEXT("Test-CoopAttack: %d/4 slots already equipped or equip requests accepted. Equipment loads asynchronously."), AcceptedCount));
#endif
}
