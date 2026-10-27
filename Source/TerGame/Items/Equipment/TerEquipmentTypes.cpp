// Copyright Epic Games, Inc. All Rights Reserved.

#include "Items/Equipment/TerEquipmentTypes.h"

namespace TerEquipmentSlotTags
{
	UE_DEFINE_GAMEPLAY_TAG(CharacterModule_Common, "Ter.Item.Equipment.Slot.CharacterModule.Common");
	UE_DEFINE_GAMEPLAY_TAG(Root, "Ter.Item.Equipment.Slot");
	UE_DEFINE_GAMEPLAY_TAG(Weapon_Katana, "Ter.Item.Equipment.Slot.Weapon.Katana");
	UE_DEFINE_GAMEPLAY_TAG(Weapon_GreatSword, "Ter.Item.Equipment.Slot.Weapon.GreatSword");
	UE_DEFINE_GAMEPLAY_TAG(CharacterModule_Head, "Ter.Item.Equipment.Slot.CharacterModule.Head");
	UE_DEFINE_GAMEPLAY_TAG(CharacterModule_Torso, "Ter.Item.Equipment.Slot.CharacterModule.Torso");
	UE_DEFINE_GAMEPLAY_TAG(CharacterModule_Arm, "Ter.Item.Equipment.Slot.CharacterModule.Arm");
	UE_DEFINE_GAMEPLAY_TAG(CharacterModule_Leg, "Ter.Item.Equipment.Slot.CharacterModule.Leg");
	UE_DEFINE_GAMEPLAY_TAG(BurstModule, "Ter.Item.Equipment.Slot.BurstModule");
	UE_DEFINE_GAMEPLAY_TAG(BurstModule_1, "Ter.Item.Equipment.Slot.BurstModule.1");
	UE_DEFINE_GAMEPLAY_TAG(BurstModule_2, "Ter.Item.Equipment.Slot.BurstModule.2");
	UE_DEFINE_GAMEPLAY_TAG(BurstModule_3, "Ter.Item.Equipment.Slot.BurstModule.3");
	UE_DEFINE_GAMEPLAY_TAG(BurstModule_4, "Ter.Item.Equipment.Slot.BurstModule.4");
	UE_DEFINE_GAMEPLAY_TAG(BurstModule_Common, "Ter.Item.Equipment.Slot.BurstModule.Common");
}

namespace TerEquipmentActorTags
{
	UE_DEFINE_GAMEPLAY_TAG(Root, "Ter.Item.Equipment.Actor");
	UE_DEFINE_GAMEPLAY_TAG(CooperativeAttack, "Ter.Item.Equipment.Actor.CooperativeAttack");
}

namespace TerEquipmentSlots
{
	int32 GetBurstNumber(const FGameplayTag SlotType)
	{
		if (SlotType == TerEquipmentSlotTags::BurstModule_1) return 1;
		if (SlotType == TerEquipmentSlotTags::BurstModule_2) return 2;
		if (SlotType == TerEquipmentSlotTags::BurstModule_3) return 3;
		if (SlotType == TerEquipmentSlotTags::BurstModule_4) return 4;
		return 0;
	}

	const FTerEquipmentSlot Katana(TerEquipmentSlotTags::Weapon_Katana);
	const FTerEquipmentSlot GreatSword(TerEquipmentSlotTags::Weapon_GreatSword);
}

bool FTerEquipmentSlot::IsValidSlotType(const FGameplayTag Tag)
{
	return Tag.IsValid() && Tag != TerEquipmentSlotTags::Root && Tag.MatchesTag(TerEquipmentSlotTags::Root);
}

bool TerEquipmentSlotCompatibility::IsCommonItemType(const FGameplayTag SlotType)
{
	static const FName CommonName(TEXT("Common"));
	const FGameplayTag Group = SlotType.RequestDirectParent();
	return FTerEquipmentSlot::IsValidSlotType(SlotType) && Group.RequestDirectParent() == TerEquipmentSlotTags::Root &&
		SlotType.GetTagLeafName() == CommonName;
}

bool TerEquipmentSlotCompatibility::CanEquip(const FGameplayTag ItemSlotType, const FGameplayTag DestinationSlotType)
{
	if (!FTerEquipmentSlot::IsValidSlotType(ItemSlotType) || !FTerEquipmentSlot::IsValidSlotType(DestinationSlotType) ||
		IsCommonItemType(DestinationSlotType))
	{
		return false;
	}
	if (IsCommonItemType(ItemSlotType))
	{
		return ItemSlotType.RequestDirectParent() == DestinationSlotType.RequestDirectParent();
	}
	return ItemSlotType == DestinationSlotType;
}
