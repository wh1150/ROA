#include "TerPlayerSpec.h"

#include "TerAttackMotionPreset.h"

UTerAttackMotionData* FTerPlayerSpec::GetAttackData(ETerAttackType AttackType) const
{
	return CurrentAttackPreset ? CurrentAttackPreset->GetAttackData(AttackType) : nullptr;
}

void FTerPlayerSpec::SetCurrentAttackPreset(const UTerAttackMotionPreset* Preset, UObject* Outer)
{
	CurrentAttackPreset = Preset ? Preset->CreateRuntimeCopy(Outer) : nullptr;
}

void FTerPlayerSpec::ResetCurrentAttackPreset(UObject* Outer)
{
	SetCurrentAttackPreset(DefaultAttackPreset, Outer);
}
