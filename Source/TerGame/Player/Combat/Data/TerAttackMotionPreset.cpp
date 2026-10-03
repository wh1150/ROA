#include "TerAttackMotionPreset.h"

#include "Items/TerItemTags.h"
#include "TerAttackMotionData.h"
#include "UObject/UObjectGlobals.h"

UTerAttackMotionData* UTerAttackMotionPreset::GetAttackData(const FGameplayTag AttackTag) const
{
	const TObjectPtr<UTerAttackMotionData>* Motion = AttackMotionsByTag.Find(AttackTag);
	return Motion ? Motion->Get() : nullptr;
}

UTerAttackMotionPreset* UTerAttackMotionPreset::CreateRuntimeCopy(UObject* Outer) const
{
	UTerAttackMotionPreset* Copy = DuplicateObject(this, Outer, MakeUniqueObjectName(Outer, GetClass()));
	Copy->ClearFlags(RF_Public | RF_Standalone);
	Copy->SetFlags(RF_Transient);
	for (TPair<FGameplayTag, TObjectPtr<UTerAttackMotionData>>& Entry : Copy->AttackMotionsByTag)
	{
		if (Entry.Value)
		{
			Entry.Value = Entry.Value->CreateRuntimeCopy(Copy);
		}
	}
	return Copy;
}
