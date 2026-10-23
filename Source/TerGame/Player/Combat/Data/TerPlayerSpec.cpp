#include "TerPlayerSpec.h"

#include "TerAttackMotionPreset.h"
#include "TerAttackMotionData.h"
#include "TerBurstSlotUpgradeModuleData.h"

UTerAttackMotionData* FTerPlayerSpec::GetAttackData(const FGameplayTag AttackTag) const
{
	if (CurrentAttackPreset)
	{
		if (UTerAttackMotionData* CurrentAttackData = CurrentAttackPreset->GetAttackData(AttackTag))
		{
			return CurrentAttackData;
		}
	}

	return nullptr;
}

bool FTerPlayerSpec::TryEquipBurstSlotUpgradeModule(
	const FGameplayTag AttackTag,
	UTerBurstSlotUpgradeModuleData* Module,
	FString& OutError)
{
	OutError.Reset();
	const UTerAttackMotionData* AttackData = GetAttackData(AttackTag);
	if (!AttackData || AttackData->AttackType != ETerAttackType::Burst)
	{
		OutError = TEXT("The current attack preset has no Burst attack for this tag.");
		return false;
	}
	if (!IsValid(Module))
	{
		OutError = TEXT("A Burst Slot Upgrade Module is required.");
		return false;
	}

	BurstSlotUpgradeModules.Add(AttackTag, Module);
	return true;
}

UTerBurstSlotUpgradeModuleData* FTerPlayerSpec::GetEquippedBurstSlotUpgradeModule(
	const FGameplayTag AttackTag) const
{
	const TObjectPtr<UTerBurstSlotUpgradeModuleData>* Module = BurstSlotUpgradeModules.Find(AttackTag);
	return Module ? Module->Get() : nullptr;
}

bool FTerPlayerSpec::UnequipBurstSlotUpgradeModule(const FGameplayTag AttackTag)
{
	return BurstSlotUpgradeModules.Remove(AttackTag) > 0;
}

void FTerPlayerSpec::SetAttackPresetForSlot(
	const FTerEquipmentSlot EquipmentSlot,
	const UTerAttackMotionPreset* Preset,
	UObject* Outer)
{
	if (!EquipmentSlot.IsValid())
	{
		return;
	}
	if (Preset)
	{
		AttackPresetsBySlot.Add(EquipmentSlot, Preset);
	}
	else
	{
		AttackPresetsBySlot.Remove(EquipmentSlot);
	}
	RebuildCurrentAttackPreset(Outer);
}

void FTerPlayerSpec::ClearAttackPresetForSlot(const FTerEquipmentSlot EquipmentSlot, UObject* Outer)
{
	if (!EquipmentSlot.IsValid())
	{
		return;
	}
	AttackPresetsBySlot.Remove(EquipmentSlot);
	RebuildCurrentAttackPreset(Outer);
}

void FTerPlayerSpec::ResetCurrentAttackPreset(UObject* Outer)
{
	AttackPresetsBySlot.Reset();
	RebuildCurrentAttackPreset(Outer);
}

void FTerPlayerSpec::RebuildCurrentAttackPreset(UObject* Outer)
{
	CurrentAttackPreset = DefaultAttackPreset ? DefaultAttackPreset->CreateRuntimeCopy(Outer) : nullptr;
	const FTerEquipmentSlot Slots[] = { TerEquipmentSlots::Katana, TerEquipmentSlots::GreatSword };
	for (const FTerEquipmentSlot EquipmentSlot : Slots)
	{
		const TObjectPtr<const UTerAttackMotionPreset>* SourcePreset = AttackPresetsBySlot.Find(EquipmentSlot);
		if (!SourcePreset || !*SourcePreset)
		{
			continue;
		}
		if (!CurrentAttackPreset)
		{
			CurrentAttackPreset = (*SourcePreset)->CreateRuntimeCopy(Outer);
			continue;
		}
		CurrentAttackPreset->ApplyOverrides(**SourcePreset);
	}
}
