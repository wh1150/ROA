#include "TerAttackMotionData.h"

#include "TerAttackChargeData.h"
#include "TerAttackDataVersion.h"
#include "TerAttackFollowUpData.h"
#include "TerChargeMotionData.h"
#include "Serialization/Archive.h"
#include "UObject/UObjectGlobals.h"
#include "UObject/PropertyPortFlags.h"

void UTerAttackMotionData::Serialize(FArchive& Ar)
{
	Ar.UsingCustomVersion(FTerAttackDataVersion::GUID);
	Super::Serialize(Ar);
	if (Ar.IsLoading() && Ar.IsPersistent() && !Ar.IsTransacting() && !(Ar.GetPortFlags() & PPF_Duplicate) &&
		Ar.CustomVer(FTerAttackDataVersion::GUID) < FTerAttackDataVersion::StructSettings)
	{
		DamageSettings.DamageMultiplier = DamageMultiplier;
		DamageSettings.PoiseDamageMultiplier = PoiseDamageMultiplier;
		DamageSettings.ReactionStage = ReactionStage;
	}
}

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
