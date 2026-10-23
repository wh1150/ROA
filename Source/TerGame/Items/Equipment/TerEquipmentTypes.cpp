// Copyright Epic Games, Inc. All Rights Reserved.

#include "Items/Equipment/TerEquipmentTypes.h"

namespace TerEquipmentSlotTags
{
	UE_DEFINE_GAMEPLAY_TAG(CharacterModule_Common, "Ter.Equipment.Slot.CharacterModule.Common");
	UE_DEFINE_GAMEPLAY_TAG(Root, "Ter.Equipment.Slot");
	UE_DEFINE_GAMEPLAY_TAG(Weapon_Katana, "Ter.Equipment.Slot.Weapon.Katana");
	UE_DEFINE_GAMEPLAY_TAG(Weapon_GreatSword, "Ter.Equipment.Slot.Weapon.GreatSword");
	UE_DEFINE_GAMEPLAY_TAG(CharacterModule_Head, "Ter.Equipment.Slot.CharacterModule.Head");
	UE_DEFINE_GAMEPLAY_TAG(CharacterModule_Torso, "Ter.Equipment.Slot.CharacterModule.Torso");
	UE_DEFINE_GAMEPLAY_TAG(CharacterModule_Arm, "Ter.Equipment.Slot.CharacterModule.Arm");
	UE_DEFINE_GAMEPLAY_TAG(CharacterModule_Leg, "Ter.Equipment.Slot.CharacterModule.Leg");
}

namespace TerEquipmentActorTags
{
	UE_DEFINE_GAMEPLAY_TAG(Root, "Ter.Equipment.Actor");
	UE_DEFINE_GAMEPLAY_TAG(CooperativeAttack, "Ter.Equipment.Actor.CooperativeAttack");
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

bool TerEquipmentSlotCompatibility::CanEquip(const FGameplayTag ItemSlotType, const FGameplayTag DestinationSlotType)
{
	if (!FTerEquipmentSlot::IsValidSlotType(ItemSlotType) || !FTerEquipmentSlot::IsValidSlotType(DestinationSlotType) ||
		DestinationSlotType == TerEquipmentSlotTags::CharacterModule_Common)
	{
		return false;
	}
	if (ItemSlotType == TerEquipmentSlotTags::CharacterModule_Common)
	{
		return DestinationSlotType == TerEquipmentSlotTags::CharacterModule_Head ||
			DestinationSlotType == TerEquipmentSlotTags::CharacterModule_Torso ||
			DestinationSlotType == TerEquipmentSlotTags::CharacterModule_Arm ||
			DestinationSlotType == TerEquipmentSlotTags::CharacterModule_Leg;
	}
	return ItemSlotType == DestinationSlotType;
}
