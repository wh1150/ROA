#include "TerAttackMotionPreset.h"

#include "Items/TerItemTags.h"
#include "TerAttackMotionData.h"
#include "UObject/UObjectGlobals.h"

const FTerWeakAttackMotion* UTerAttackMotionPreset::FindWeakAttack(const FGameplayTag AttackTag) const
{
	if (AttackTag == TerItemTags::Equipment_Katana_JumpAttack2)
	{
		return &JumpAttack2;
	}
	if (AttackTag == TerItemTags::Equipment_Katana_SprintAttack)
	{
		return &SprintAttack;
	}
	if (AttackTag == TerItemTags::Equipment_Katana_JumpAttack)
	{
		return &JumpAttack;
	}
	if (AttackTag == TerItemTags::Equipment_Katana_Attack1)
	{
		return &WeakAttack1;
	}
	if (AttackTag == TerItemTags::Equipment_Katana_Attack2)
	{
		return &WeakAttack2;
	}
	if (AttackTag == TerItemTags::Equipment_Katana_Attack3)
	{
		return &WeakAttack3;
	}
	if (AttackTag == TerItemTags::Equipment_Katana_Attack4)
	{
		return &WeakAttack4;
	}
	return nullptr;
}

UTerAttackMotionData* UTerAttackMotionPreset::GetAttackData(const FGameplayTag AttackTag) const
{
	if (AttackTag == TerItemTags::Equipment_GreatSword_JumpStrongAttack)
	{
		return JumpStrongAttack;
	}
	if (const FTerWeakAttackMotion* WeakAttack = FindWeakAttack(AttackTag))
	{
		return WeakAttack->MotionData;
	}
	if (AttackTag == TerItemTags::Equipment_GreatSword_Attack1)
	{
		return StrongAttack;
	}
	if (AttackTag == TerItemTags::Equipment_GreatSword_Burst1)
	{
		return BurstAttack1;
	}
	if (AttackTag == TerItemTags::Equipment_GreatSword_Burst2)
	{
		return BurstAttack2;
	}
	if (AttackTag == TerItemTags::Equipment_GreatSword_Burst3)
	{
		return BurstAttack3;
	}
	if (AttackTag == TerItemTags::Equipment_GreatSword_Burst4)
	{
		return BurstAttack4;
	}
	return nullptr;
}

float UTerAttackMotionPreset::GetAttackPlayRate(const FGameplayTag AttackTag) const
{
	const FTerWeakAttackMotion* WeakAttack = FindWeakAttack(AttackTag);
	return WeakAttack ? FMath::Max(0.01f, WeakAttack->PlayRate) : 1.0f;
}

void UTerAttackMotionPreset::ApplyOverrides(const UTerAttackMotionPreset& Preset)
{
	const auto CopyMotion = [this](TObjectPtr<UTerAttackMotionData>& Target, const TObjectPtr<UTerAttackMotionData>& Source)
	{
		if (Source)
		{
			Target = Source->CreateRuntimeCopy(this);
		}
	};
	const auto CopyWeakAttack = [&CopyMotion](FTerWeakAttackMotion& Target, const FTerWeakAttackMotion& Source)
	{
		if (Source.MotionData)
		{
			CopyMotion(Target.MotionData, Source.MotionData);
			Target.PlayRate = Source.PlayRate;
		}
	};
	CopyWeakAttack(WeakAttack1, Preset.WeakAttack1);
	CopyWeakAttack(WeakAttack2, Preset.WeakAttack2);
	CopyWeakAttack(WeakAttack3, Preset.WeakAttack3);
	CopyWeakAttack(WeakAttack4, Preset.WeakAttack4);
	CopyWeakAttack(SprintAttack, Preset.SprintAttack);
	CopyWeakAttack(JumpAttack, Preset.JumpAttack);
	CopyWeakAttack(JumpAttack2, Preset.JumpAttack2);
	CopyMotion(StrongAttack, Preset.StrongAttack);
	CopyMotion(JumpStrongAttack, Preset.JumpStrongAttack);
	CopyMotion(BurstAttack1, Preset.BurstAttack1);
	CopyMotion(BurstAttack2, Preset.BurstAttack2);
	CopyMotion(BurstAttack3, Preset.BurstAttack3);
	CopyMotion(BurstAttack4, Preset.BurstAttack4);
}

UTerAttackMotionPreset* UTerAttackMotionPreset::CreateRuntimeCopy(UObject* Outer) const
{
	UTerAttackMotionPreset* Copy = DuplicateObject(this, Outer, MakeUniqueObjectName(Outer, GetClass()));
	Copy->ClearFlags(RF_Public | RF_Standalone);
	Copy->SetFlags(RF_Transient);
	Copy->ApplyOverrides(*this);
	return Copy;
}

void UTerAttackMotionPreset::PostLoad()
{
	Super::PostLoad();
	const auto MigrateMotion = [this](TObjectPtr<UTerAttackMotionData>& Target, const FGameplayTag AttackTag)
	{
		if (!Target)
		{
			if (const TObjectPtr<UTerAttackMotionData>* Motion = AttackMotionsByTag.Find(AttackTag))
			{
				Target = *Motion;
			}
		}
	};
	MigrateMotion(WeakAttack1.MotionData, TerItemTags::Equipment_Katana_Attack1);
	MigrateMotion(WeakAttack2.MotionData, TerItemTags::Equipment_Katana_Attack2);
	MigrateMotion(WeakAttack3.MotionData, TerItemTags::Equipment_Katana_Attack3);
	MigrateMotion(WeakAttack4.MotionData, TerItemTags::Equipment_Katana_Attack4);
	MigrateMotion(StrongAttack, TerItemTags::Equipment_GreatSword_Attack1);
	MigrateMotion(BurstAttack1, TerItemTags::Equipment_GreatSword_Burst1);
	MigrateMotion(BurstAttack2, TerItemTags::Equipment_GreatSword_Burst2);
	MigrateMotion(BurstAttack3, TerItemTags::Equipment_GreatSword_Burst3);
	MigrateMotion(BurstAttack4, TerItemTags::Equipment_GreatSword_Burst4);
	AttackMotionsByTag.Reset();
}
