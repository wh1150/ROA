#include "Boss/TerBossArmorComponent.h"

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
	const float Damage = MitigateDamage(RawDamage);
	BreakArmor(ArmorType, BreakCount);
	return Damage;
}

float UBossArmorComponent::MitigateDamage(const float RawDamage) const
{
	return FMath::Max(0.0f, RawDamage) * (1.0f - GetDamageReduction());
}

bool UBossArmorComponent::ApplyArmorDamage(const int32 Weak, const int32 Strong, const int32 Special)
{
	return BreakArmor(EBossArmorType::Weak, Weak)
		+ BreakArmor(EBossArmorType::Strong, Strong)
		+ BreakArmor(EBossArmorType::Special, Special) > 0;
}

bool UBossArmorComponent::HasAnyArmor() const
{
	for (const int32 Armor : CurrentArmor)
	{
		if (Armor > 0)
		{
			return true;
		}
	}
	return false;
}

int32 UBossArmorComponent::BreakArmor(const EBossArmorType ArmorType, const int32 BreakCount)
{
	int32& Armor = CurrentArmor[static_cast<uint8>(ArmorType)];
	const int32 Broken = FMath::Min(Armor, FMath::Max(0, BreakCount));
	if (Broken > 0)
	{
		Armor -= Broken;
		OnArmorChanged.Broadcast(ArmorType, Armor);
	}
	return Broken;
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
