// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "NativeGameplayTags.h"
#include "TerEquipmentTypes.generated.h"

namespace TerEquipmentSlotTags
{
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Root);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Weapon_Katana);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Weapon_GreatSword);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(CharacterModule_Head);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(CharacterModule_Torso);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(CharacterModule_Arm);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(CharacterModule_Leg);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(CharacterModule_Common);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(BurstModule);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(BurstModule_1);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(BurstModule_2);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(BurstModule_3);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(BurstModule_4);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(BurstModule_Common);
}

/** Actors that equipped content asks the pawn to spawn; classes come from the EquipmentManager's registry. */
namespace TerEquipmentActorTags
{
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Root);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(CooperativeAttack);
}

/** Item type -> physical slot type. Common is an item type, never a layout cell. */
namespace TerEquipmentSlotCompatibility
{
	/** Ter.Item.Equipment.Slot.<Group>.Common is reserved for item types. */
	TERGAME_API bool IsCommonItemType(FGameplayTag SlotType);
	TERGAME_API bool CanEquip(FGameplayTag ItemSlotType, FGameplayTag DestinationSlotType);
}

/** An equipment position. Indices are zero-based within a slot type. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerEquipmentSlot
{
	GENERATED_BODY()

	FTerEquipmentSlot() = default;
	explicit FTerEquipmentSlot(FGameplayTag InSlotType, int32 InSlotIndex = 0)
		: SlotType(InSlotType), SlotIndex(InSlotIndex) {}

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Equipment", meta=(Categories="Ter.Item.Equipment.Slot"))
	FGameplayTag SlotType;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Equipment", meta=(ClampMin="0"))
	int32 SlotIndex = 0;

	static bool IsValidSlotType(FGameplayTag Tag);
	bool IsValid() const { return IsValidSlotType(SlotType) && SlotIndex >= 0; }
	FString ToString() const { return FString::Printf(TEXT("%s[%d]"), *SlotType.ToString(), SlotIndex); }
	bool operator==(const FTerEquipmentSlot& Other) const { return SlotType == Other.SlotType && SlotIndex == Other.SlotIndex; }
	bool operator!=(const FTerEquipmentSlot& Other) const { return !(*this == Other); }
	friend uint32 GetTypeHash(const FTerEquipmentSlot& Slot) { return HashCombine(GetTypeHash(Slot.SlotType), GetTypeHash(Slot.SlotIndex)); }
};

template<> struct TStructOpsTypeTraits<FTerEquipmentSlot> : TStructOpsTypeTraitsBase2<FTerEquipmentSlot>
{
	enum { WithIdenticalViaEquality = true };
};

/** Authored on the PlayerState equipment manager; all cells share the equipped tag. */
USTRUCT(BlueprintType)
struct TERGAME_API FTerEquipmentSlotLayout
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Equipment")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Equipment", meta=(Categories="Ter.Item.Equipment.Slot"))
	FGameplayTag SlotType;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Equipment", meta=(ClampMin="1"))
	int32 SlotCount = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Equipment", meta=(Categories="Ter.Item.Equipment.Equipped"))
	FGameplayTag EquippedTag;
};

/** Fixed combat semantics (D21), independent of the configurable module layout. */
namespace TerEquipmentSlots
{
	/** Returns 1..4 for exact numbered BurstModule types, or 0 for any other type. */
	TERGAME_API int32 GetBurstNumber(FGameplayTag SlotType);
	TERGAME_API extern const FTerEquipmentSlot Katana;
	TERGAME_API extern const FTerEquipmentSlot GreatSword;
}
