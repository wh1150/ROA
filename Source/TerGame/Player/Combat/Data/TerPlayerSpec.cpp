#include "TerPlayerSpec.h"

#include "TerAttackMotionPreset.h"
#include "TerAttackMotionData.h"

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
