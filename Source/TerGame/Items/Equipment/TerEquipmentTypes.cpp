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
	UE_DEFINE_GAMEPLAY_TAG(BurstModule_Common, "Ter.Item.Equipment.Slot.BurstModule.Common");
	UE_DEFINE_GAMEPLAY_TAG(Frame, "Ter.Item.Equipment.Slot.Frame");
}

namespace TerEquipmentActorTags
{
	UE_DEFINE_GAMEPLAY_TAG(Root, "Ter.Item.Equipment.Actor");
	UE_DEFINE_GAMEPLAY_TAG(CooperativeAttack, "Ter.Item.Equipment.Actor.CooperativeAttack");
}

namespace TerEquipmentSlots
{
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
		const FGameplayTag ItemGroup = ItemSlotType.RequestDirectParent();
		return ItemGroup == DestinationSlotType || ItemGroup == DestinationSlotType.RequestDirectParent();
	}
	return ItemSlotType == DestinationSlotType;
}
