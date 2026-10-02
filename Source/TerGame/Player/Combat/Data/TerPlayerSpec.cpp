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

void FTerPlayerSpec::SetCurrentAttackPreset(const UTerAttackMotionPreset* Preset, UObject* Outer)
{
	CurrentAttackPreset = DefaultAttackPreset ? DefaultAttackPreset->CreateRuntimeCopy(Outer) : nullptr;
	if (!Preset || Preset == DefaultAttackPreset)
	{
		return;
	}

	if (!CurrentAttackPreset)
	{
		CurrentAttackPreset = Preset->CreateRuntimeCopy(Outer);
		return;
	}

	for (const TPair<FGameplayTag, TObjectPtr<UTerAttackMotionData>>& Entry : Preset->AttackMotionsByTag)
	{
		if (Entry.Value)
		{
			CurrentAttackPreset->AttackMotionsByTag.Add(
				Entry.Key,
				Entry.Value->CreateRuntimeCopy(CurrentAttackPreset));
		}
	}
}

void FTerPlayerSpec::ResetCurrentAttackPreset(UObject* Outer)
{
	SetCurrentAttackPreset(DefaultAttackPreset, Outer);
}
