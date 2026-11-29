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
	UE_DEFINE_GAMEPLAY_TAG(Skeletal_Head, "Ter.Item.Equipment.Slot.Skeletal.Head");
	UE_DEFINE_GAMEPLAY_TAG(Skeletal_Hair, "Ter.Item.Equipment.Slot.Skeletal.Hair");
	UE_DEFINE_GAMEPLAY_TAG(Skeletal_Torso, "Ter.Item.Equipment.Slot.Skeletal.Torso");
	UE_DEFINE_GAMEPLAY_TAG(Skeletal_Arm, "Ter.Item.Equipment.Slot.Skeletal.Arm");
	UE_DEFINE_GAMEPLAY_TAG(Skeletal_Leg, "Ter.Item.Equipment.Slot.Skeletal.Leg");
	UE_DEFINE_GAMEPLAY_TAG(Skeletal_Outfit, "Ter.Item.Equipment.Slot.Skeletal.Outfit");
	UE_DEFINE_GAMEPLAY_TAG(Static_Common, "Ter.Item.Equipment.Slot.Static.Common");
	UE_DEFINE_GAMEPLAY_TAG(Static_HeadDeco, "Ter.Item.Equipment.Slot.Static.HeadDeco");
	UE_DEFINE_GAMEPLAY_TAG(Static_Shoulder, "Ter.Item.Equipment.Slot.Static.Shoulder");
	UE_DEFINE_GAMEPLAY_TAG(Static_Back, "Ter.Item.Equipment.Slot.Static.Back");
	UE_DEFINE_GAMEPLAY_TAG(Static_Spine, "Ter.Item.Equipment.Slot.Static.Spine");
	UE_DEFINE_GAMEPLAY_TAG(Static_Tailbone, "Ter.Item.Equipment.Slot.Static.Tailbone");
	UE_DEFINE_GAMEPLAY_TAG(Static_Elbow, "Ter.Item.Equipment.Slot.Static.Elbow");
	UE_DEFINE_GAMEPLAY_TAG(Static_Hand, "Ter.Item.Equipment.Slot.Static.Hand");
	UE_DEFINE_GAMEPLAY_TAG(Static_Knee, "Ter.Item.Equipment.Slot.Static.Knee");
	UE_DEFINE_GAMEPLAY_TAG(Static_Foot, "Ter.Item.Equipment.Slot.Static.Foot");

	TConstArrayView<FGameplayTag> AppearanceSkeletalSlots()
	{
		static const FGameplayTag Slots[] = { Skeletal_Head, Skeletal_Hair, Skeletal_Torso, Skeletal_Arm, Skeletal_Leg, Skeletal_Outfit };
		return MakeArrayView(Slots);
	}

	TConstArrayView<FGameplayTag> AppearanceStaticSlots()
	{
		// 이미지 순서(위 -> 아래): 머리 장식, 견갑, 등, 척추, 꼬리뼈, 팔꿈치, 손, 무릎, 발
		static const FGameplayTag Slots[] = { Static_HeadDeco, Static_Shoulder, Static_Back, Static_Spine, Static_Tailbone,
			Static_Elbow, Static_Hand, Static_Knee, Static_Foot };
		return MakeArrayView(Slots);
	}

	FName GetStaticPointName(const FGameplayTag SlotType)
	{
		if (!SlotType.IsValid() || SlotType == Static_Common || SlotType.RequestDirectParent() != Static_Common.GetTag().RequestDirectParent())
		{
			return NAME_None;
		}
		return SlotType.GetTagLeafName();
	}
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
