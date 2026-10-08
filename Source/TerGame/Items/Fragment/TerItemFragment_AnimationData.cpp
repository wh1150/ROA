// Copyright Epic Games, Inc. All Rights Reserved.

#include "Items/Fragment/TerItemFragment_AnimationData.h"

#include "Items/Equipment/TerEquipmentTypes.h"
#include "Items/Fragment/TerItemFragment_Equippable.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemTags.h"
#include "Player/Combat/Data/TerAttackMotionData.h"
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

	const FGameplayTag SlotRootTag = EquippableFragment->EquipmentSlot == ETerEquipmentSlot::Katana
		? TerItemTags::Equipment_Katana
		: EquippableFragment->EquipmentSlot == ETerEquipmentSlot::GreatSword
			? TerItemTags::Equipment_GreatSword
			: FGameplayTag();
	if (!SlotRootTag.IsValid())
	{
		return Result;
	}

	for (const TPair<FGameplayTag, TObjectPtr<UTerAttackMotionData>>& Entry : Preset->AttackMotionsByTag)
	{
		if (Entry.Key == SlotRootTag || !Entry.Key.MatchesTag(SlotRootTag))
		{
			Context.AddError(FText::Format(
				LOCTEXT("InvalidWeaponAttackTag", "AttackMotionPreset tag {0} must be under the {1} weapon tag."),
				FText::FromName(Entry.Key.GetTagName()),
				FText::FromName(SlotRootTag.GetTagName())));
			Result = EDataValidationResult::Invalid;
		}
	}

	return Result;
}
#endif

#undef LOCTEXT_NAMESPACE
