#include "Boss/BossArmorComponent.h"

UBossArmorComponent::UBossArmorComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UBossArmorComponent::InitArmor(int32 Weak, int32 Strong, int32 Special, float InMaxDamageReduction)
{
	MaxArmor[static_cast<uint8>(EBossArmorType::Weak)] = FMath::Max(0, Weak);
	MaxArmor[static_cast<uint8>(EBossArmorType::Strong)] = FMath::Max(0, Strong);
	MaxArmor[static_cast<uint8>(EBossArmorType::Special)] = FMath::Max(0, Special);
	MaxDamageReduction = FMath::Clamp(InMaxDamageReduction, 0.0f, 1.0f);
	RestoreArmor();
}

void UBossArmorComponent::RestoreArmor()
{
	for (int32 Index = 0; Index < ArmorTypeCount; ++Index)
	{
		CurrentArmor[Index] = MaxArmor[Index];
		OnArmorChanged.Broadcast(static_cast<EBossArmorType>(Index), CurrentArmor[Index]);
	}
}

EBossArmorType UBossArmorComponent::GetArmorTypeForAttack(ETerAttackInput Input, int32 ComboIndex)
{
	if (ComboIndex >= BurstComboIndex)
	{
		return EBossArmorType::Special;
	}
	return Input == ETerAttackInput::Weak ? EBossArmorType::Weak : EBossArmorType::Strong;
}

float UBossArmorComponent::ResolveHit(EBossArmorType ArmorType, int32 BreakCount, float RawDamage)
{
	const float Damage = RawDamage * (1.0f - GetDamageReduction());
	int32& Armor = CurrentArmor[static_cast<uint8>(ArmorType)];
	const int32 Broken = FMath::Min(Armor, FMath::Max(0, BreakCount));
	if (Broken > 0)
	{
		Armor -= Broken;
		OnArmorChanged.Broadcast(ArmorType, Armor);
	}
	return Damage;
}

float UBossArmorComponent::GetDamageReduction() const
{
	int32 Max = 0;
	int32 Current = 0;
	for (int32 Index = 0; Index < ArmorTypeCount; ++Index)
	{
		Max += MaxArmor[Index];
		Current += CurrentArmor[Index];
	}
	return Max > 0 ? MaxDamageReduction * Current / Max : 0.0f;
}
