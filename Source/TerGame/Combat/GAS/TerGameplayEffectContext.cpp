#include "Combat/GAS/TerGameplayEffectContext.h"

bool FTerCombatHitData::NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess)
{
	Ar << HitId;
	bool bDirectionSuccess = false;
	AttackDirection.NetSerialize(Ar, Map, bDirectionSuccess);

	uint8 GuardableBit = bCanBeGuarded ? 1 : 0;
	Ar.SerializeBits(&GuardableBit, 1);
	uint8 HitStopBit = bHitStop ? 1 : 0;
	Ar.SerializeBits(&HitStopBit, 1);
	uint8 PerfectGuardOnlyBit = bPerfectGuardOnly ? 1 : 0;
	Ar.SerializeBits(&PerfectGuardOnlyBit, 1);
	uint8 UseAttackDirectionForGuardBit = bUseAttackDirectionForGuard ? 1 : 0;
	Ar.SerializeBits(&UseAttackDirectionForGuardBit, 1);
	uint8 NormalGuardOnlyBit = bNormalGuardOnly ? 1 : 0;
	Ar.SerializeBits(&NormalGuardOnlyBit, 1);
	if (Ar.IsLoading())
	{
		bCanBeGuarded = GuardableBit != 0;
		bHitStop = HitStopBit != 0;
		bPerfectGuardOnly = PerfectGuardOnlyBit != 0;
		bUseAttackDirectionForGuard = UseAttackDirectionForGuardBit != 0;
		bNormalGuardOnly = NormalGuardOnlyBit != 0;
	}

	bool bStageSuccess = false;
	ReactionStage.NetSerialize(Ar, Map, bStageSuccess);
	uint8 AttackTypeByte = static_cast<uint8>(AttackType);
	Ar << AttackTypeByte;
	if (Ar.IsLoading())
	{
		AttackType = static_cast<ETerAttackType>(AttackTypeByte);
	}

	bool bAttackTagSuccess = true;
	AttackTag.NetSerialize(Ar, Map, bAttackTagSuccess);

	bool bHitScreenEffectOverrideSuccess = true;
	HitScreenEffectOverride.NetSerialize(Ar, Map, bHitScreenEffectOverrideSuccess);

	bool bSourceSuccess = false;
	AttackSource.NetSerialize(Ar, Map, bSourceSuccess);
	bOutSuccess = bDirectionSuccess && bStageSuccess && bAttackTagSuccess
		&& bHitScreenEffectOverrideSuccess && bSourceSuccess;
	return true;
}

void FTerCombatHitData::SetAttackDirection(const FVector& InAttackDirection)
{
	AttackDirection = InAttackDirection.GetSafeNormal();
}

UScriptStruct* FTerGameplayEffectContext::GetScriptStruct() const
{
	return StaticStruct();
}

FGameplayEffectContext* FTerGameplayEffectContext::Duplicate() const
{
	FTerGameplayEffectContext* NewContext = new FTerGameplayEffectContext();
	*NewContext = *this;
	if (const FHitResult* ExistingHitResult = GetHitResult())
	{
		NewContext->AddHitResult(*ExistingHitResult, true);
	}
	return NewContext;
}

bool FTerGameplayEffectContext::NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess)
{
	bool bParentSuccess = false;
	FGameplayEffectContext::NetSerialize(Ar, Map, bParentSuccess);

	uint8 HasCombatHitDataBit = bHasCombatHitData ? 1 : 0;
	Ar.SerializeBits(&HasCombatHitDataBit, 1);
	if (Ar.IsLoading())
	{
		bHasCombatHitData = HasCombatHitDataBit != 0;
		if (!bHasCombatHitData)
		{
			CombatHitData = FTerCombatHitData();
		}
	}

	bool bCombatHitDataSuccess = true;
	if (bHasCombatHitData)
	{
		CombatHitData.NetSerialize(Ar, Map, bCombatHitDataSuccess);
	}

	bOutSuccess = bParentSuccess && bCombatHitDataSuccess;
	return true;
}

void FTerGameplayEffectContext::SetCombatHitData(const FTerCombatHitData& InCombatHitData)
{
	CombatHitData = InCombatHitData;
	bHasCombatHitData = true;
}

void FTerGameplayEffectContext::ClearCombatHitData()
{
	CombatHitData = FTerCombatHitData();
	bHasCombatHitData = false;
}

const FTerCombatHitData* FTerGameplayEffectContext::GetCombatHitData() const
{
	return bHasCombatHitData ? &CombatHitData : nullptr;
}

FTerGameplayEffectContext* FTerGameplayEffectContext::Extract(FGameplayEffectContextHandle& Handle)
{
	FGameplayEffectContext* Context = Handle.Get();
	return Context && Context->GetScriptStruct()->IsChildOf(StaticStruct())
		? static_cast<FTerGameplayEffectContext*>(Context)
		: nullptr;
}

const FTerGameplayEffectContext* FTerGameplayEffectContext::Extract(const FGameplayEffectContextHandle& Handle)
{
	const FGameplayEffectContext* Context = Handle.Get();
	return Context && Context->GetScriptStruct()->IsChildOf(StaticStruct())
		? static_cast<const FTerGameplayEffectContext*>(Context)
		: nullptr;
}
