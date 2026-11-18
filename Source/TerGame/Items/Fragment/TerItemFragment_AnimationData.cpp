// Copyright Epic Games, Inc. All Rights Reserved.

#include "Items/Fragment/TerItemFragment_AnimationData.h"

#include "Items/Equipment/TerEquipmentTypes.h"
#include "Items/Fragment/TerItemFragment_Equippable.h"
#include "Items/TerItemDefinition.h"
#include "Player/Combat/Data/TerAttackMotionPreset.h"
#include "Player/Combat/Data/TerGuardMotionData.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerItemFragment_AnimationData)

#define LOCTEXT_NAMESPACE "TerItemFragment_AnimationData"

#if WITH_EDITOR
EDataValidationResult UTerItemFragment_AnimationData::ValidateFragment(
	const UTerItemDefinition& OwnerDefinition,
	FDataValidationContext& Context) const
{
	EDataValidationResult Result = EDataValidationResult::Valid;
	if (!GuardMotionData.IsNull() && !GuardMotionData.LoadSynchronous())
	{
		Context.AddError(LOCTEXT("UnresolvedGuardMotionData", "The AnimationData Fragment's GuardMotionData could not be loaded."));
		Result = EDataValidationResult::Invalid;
	}
	if (AttackMotionPreset.IsNull())
	{
		return Result;
	}

	const UTerAttackMotionPreset* Preset = AttackMotionPreset.LoadSynchronous();
	if (!Preset)
	{
		Context.AddError(LOCTEXT("UnresolvedAttackMotionPreset", "The AnimationData Fragment's AttackMotionPreset could not be loaded."));
		return EDataValidationResult::Invalid;
	}

	const UTerItemFragment_Equippable* EquippableFragment = OwnerDefinition.FindFragment<UTerItemFragment_Equippable>();
	if (!EquippableFragment)
	{
		Context.AddError(LOCTEXT("MissingEquippableFragment", "An AnimationData Fragment requires an Equippable Fragment."));
		return EDataValidationResult::Invalid;
	}

	const bool bHasWeakAttacks = Preset->WeakAttack1.MotionData || Preset->WeakAttack2.MotionData
		|| Preset->WeakAttack3.MotionData || Preset->WeakAttack4.MotionData;
	const bool bHasStrongAttacks = Preset->StrongAttack || Preset->BurstAttack1 || Preset->BurstAttack2
		|| Preset->BurstAttack3 || Preset->BurstAttack4;
	const FGameplayTag SlotType = EquippableFragment->GetSlotType(OwnerDefinition);
	if ((SlotType == TerEquipmentSlotTags::Weapon_Katana && bHasStrongAttacks)
		|| (SlotType == TerEquipmentSlotTags::Weapon_GreatSword && bHasWeakAttacks))
	{
		Context.AddError(LOCTEXT("InvalidWeaponAttackSlots",
			"A Katana preset can only override weak attacks. A GreatSword preset can only override strong and burst attacks."));
		Result = EDataValidationResult::Invalid;
	}

	return Result;
}
#endif

#undef LOCTEXT_NAMESPACE
