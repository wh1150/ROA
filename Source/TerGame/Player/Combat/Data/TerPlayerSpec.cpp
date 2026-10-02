#include "TerPlayerSpec.h"

#include "TerAttackMotionData.h"
#include "TerAttackMotionPreset.h"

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
	const ETerEquipmentSlot EquipmentSlot,
	const UTerAttackMotionPreset* Preset,
	UObject* Outer)
{
	if (EquipmentSlot == ETerEquipmentSlot::None)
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

void FTerPlayerSpec::ClearAttackPresetForSlot(const ETerEquipmentSlot EquipmentSlot, UObject* Outer)
{
	if (EquipmentSlot == ETerEquipmentSlot::None)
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
	const ETerEquipmentSlot Slots[] = { ETerEquipmentSlot::Katana, ETerEquipmentSlot::GreatSword };
	for (const ETerEquipmentSlot EquipmentSlot : Slots)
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
		for (const TPair<FGameplayTag, TObjectPtr<UTerAttackMotionData>>& Entry : (*SourcePreset)->AttackMotionsByTag)
		{
			if (Entry.Value)
			{
				CurrentAttackPreset->AttackMotionsByTag.Add(Entry.Key, Entry.Value->CreateRuntimeCopy(CurrentAttackPreset));
			}
		}
	}
}
