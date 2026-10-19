// Copyright Epic Games, Inc. All Rights Reserved.

#include "Items/Equipment/TerEquipmentTypes.h"

namespace TerEquipmentSlotTags
{
	UE_DEFINE_GAMEPLAY_TAG(Root, "Ter.Equipment.Slot");
	UE_DEFINE_GAMEPLAY_TAG(Weapon_Katana, "Ter.Equipment.Slot.Weapon.Katana");
	UE_DEFINE_GAMEPLAY_TAG(Weapon_GreatSword, "Ter.Equipment.Slot.Weapon.GreatSword");
	UE_DEFINE_GAMEPLAY_TAG(Module_Head, "Ter.Equipment.Slot.Module.Head");
	UE_DEFINE_GAMEPLAY_TAG(Module_Torso, "Ter.Equipment.Slot.Module.Torso");
	UE_DEFINE_GAMEPLAY_TAG(Module_Arm, "Ter.Equipment.Slot.Module.Arm");
	UE_DEFINE_GAMEPLAY_TAG(Module_Leg, "Ter.Equipment.Slot.Module.Leg");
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
