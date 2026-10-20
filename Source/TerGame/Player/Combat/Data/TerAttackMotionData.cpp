#include "TerAttackMotionData.h"

#include "UObject/UObjectGlobals.h"

UTerAttackMotionData* UTerAttackMotionData::CreateRuntimeCopy(UObject* Outer) const
{
	UTerAttackMotionData* Copy = DuplicateObject(this, Outer, MakeUniqueObjectName(Outer, GetClass()));
	Copy->ClearFlags(RF_Public | RF_Standalone);
	Copy->SetFlags(RF_Transient);
	return Copy;
}

void UTerAttackMotionData::PostLoad()
{
	Super::PostLoad();
	if (bEnableFollowUpAttack)
	{
		BurstType = ETerBurstType::FollowUp;
		bEnableFollowUpAttack = false;
	}
	if (FollowUpAttack)
	{
		if (FollowUpAttacks.IsEmpty())
		{
			FollowUpAttacks.Add(FollowUpAttack);
		}
		FollowUpAttack = nullptr;
	}
}
