#include "TerAttackMotionPreset.h"

#include "TerAttackMotionData.h"
#include "UObject/UObjectGlobals.h"

UTerAttackMotionPreset::UTerAttackMotionPreset()
{
	for (uint8 Index = 0; Index <= static_cast<uint8>(ETerAttackType::Burst_SSS); ++Index)
	{
		AttackMotions.Add(static_cast<ETerAttackType>(Index), nullptr);
	}
}

void UTerAttackMotionPreset::PostLoad()
{
	Super::PostLoad();
	const TObjectPtr<UTerAttackMotionData> LegacyMotions[] = {Weak1, Weak2, Strong1, Strong2};
	for (uint8 Index = 0; Index <= static_cast<uint8>(ETerAttackType::Burst_SSS); ++Index)
	{
		TObjectPtr<UTerAttackMotionData>& Motion = AttackMotions.FindOrAdd(static_cast<ETerAttackType>(Index));
		if (!Motion && Index < UE_ARRAY_COUNT(LegacyMotions))
		{
			Motion = LegacyMotions[Index];
		}
	}
	Weak1 = nullptr;
	Weak2 = nullptr;
	Strong1 = nullptr;
	Strong2 = nullptr;
}

UTerAttackMotionData* UTerAttackMotionPreset::GetAttackData(ETerAttackType AttackType) const
{
	const TObjectPtr<UTerAttackMotionData>* Motion = AttackMotions.Find(AttackType);
	return Motion ? Motion->Get() : nullptr;
}

UTerAttackMotionPreset* UTerAttackMotionPreset::CreateRuntimeCopy(UObject* Outer) const
{
	UTerAttackMotionPreset* Copy = DuplicateObject(this, Outer, MakeUniqueObjectName(Outer, GetClass()));
	Copy->ClearFlags(RF_Public | RF_Standalone);
	Copy->SetFlags(RF_Transient);
	for (TPair<ETerAttackType, TObjectPtr<UTerAttackMotionData>>& Entry : Copy->AttackMotions)
	{
		if (Entry.Value)
		{
			Entry.Value = Entry.Value->CreateRuntimeCopy(Copy);
		}
	}
	return Copy;
}
