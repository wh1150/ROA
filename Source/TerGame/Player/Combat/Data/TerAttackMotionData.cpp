#include "TerAttackMotionData.h"

#include "TerAttackChargeData.h"
#include "TerAttackFollowUpData.h"
#include "TerChargeMotionData.h"
#include "UObject/UObjectGlobals.h"

UTerAttackMotionData* UTerAttackMotionData::CreateRuntimeCopy(UObject* Outer) const
{
	UTerAttackMotionData* Copy = DuplicateObject(this, Outer, MakeUniqueObjectName(Outer, GetClass()));
	Copy->ClearFlags(RF_Public | RF_Standalone);
	Copy->SetFlags(RF_Transient);
	if (ChargeData)
	{
		Copy->ChargeData = DuplicateObject(ChargeData.Get(), Copy);
		Copy->ChargeData->ClearFlags(RF_Public | RF_Standalone);
		Copy->ChargeData->SetFlags(RF_Transient);
		if (ChargeData->ChargeMotion)
		{
			Copy->ChargeData->ChargeMotion = DuplicateObject(ChargeData->ChargeMotion.Get(), Copy->ChargeData.Get());
			Copy->ChargeData->ChargeMotion->ClearFlags(RF_Public | RF_Standalone);
			Copy->ChargeData->ChargeMotion->SetFlags(RF_Transient);
		}
	}
	if (FollowUpData)
	{
		Copy->FollowUpData = DuplicateObject(FollowUpData.Get(), Copy);
		Copy->FollowUpData->ClearFlags(RF_Public | RF_Standalone);
		Copy->FollowUpData->SetFlags(RF_Transient);
	}
	return Copy;
}
