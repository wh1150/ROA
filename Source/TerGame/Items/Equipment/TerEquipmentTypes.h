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
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(BurstModule_Common);
	// 외형 스켈레탈 칸(사용자 2026-11-25): 엘리 몸 파츠 컴포넌트의 스켈레탈 메시를 바꾼다. 머리/몸통/팔/다리는 교체만, 헤어/의상은 해제하면 숨긴다.
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Skeletal_Head);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Skeletal_Hair);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Skeletal_Torso);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Skeletal_Arm);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Skeletal_Leg);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Skeletal_Outfit);
	// 외형 스태틱 포인트(사용자 2026-11-25 이미지 9곳): 바디 파츠를 포인트 뼈에 붙인다. 지금은 모두 자유 부착(Static.Common 아이템은 어느 포인트에나).
	// 날개는 Back, 꼬리는 Tailbone(이전 외장 프레임 칸을 대체).
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Static_Common);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Static_HeadDeco);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Static_Shoulder);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Static_Back);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Static_Spine);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Static_Tailbone);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Static_Elbow);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Static_Hand);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Static_Knee);
	TERGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Static_Foot);

	// 외형 탭에 나오는 칸 순서(아이템 칸 배치와 UI가 같은 목록을 쓴다).
	TERGAME_API TConstArrayView<FGameplayTag> AppearanceSkeletalSlots();
	TERGAME_API TConstArrayView<FGameplayTag> AppearanceStaticSlots();
	// Static.<Point> -> 바디 파츠 슬롯 이름(<Point>). 스태틱 칸이 아니면 None.
	TERGAME_API FName GetStaticPointName(FGameplayTag SlotType);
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

	/** Swap only (2026-11-25, appearance Head/Torso/Arm/Leg = Ellie's own body): another item may replace the equipped one,
	 *  but public unequip requests (UnequipItem, ClearEquipment, the unequip cheat) leave the cell filled. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Equipment")
	bool bSwapOnly = false;
};

/** Fixed combat semantics (D21), independent of the configurable module layout. */
namespace TerEquipmentSlots
{
	TERGAME_API extern const FTerEquipmentSlot Katana;
	TERGAME_API extern const FTerEquipmentSlot GreatSword;
}
