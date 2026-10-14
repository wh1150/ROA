#include "UI/Viewmodel/TerTargetInfoViewModel.h"

#include "UI/TargetInfo/TerTargetInfoComponent.h"
#include "UI/Viewmodel/TerArmorInfoViewModel.h"

void UTerTargetInfoViewModel::Initialize(UTerTargetInfoComponent* Source)
{
    SourceComponent = Source;
    SetDisplayName(Source ? Source->DisplayName : FText::GetEmpty());
    SetHealth(Source ? Source->Health : 0.0f, Source ? Source->MaxHealth : 1.0f);
    SetArmorList(Source ? Source->ArmorBindings : TArray<FTerTargetArmorBinding>());
}

void UTerTargetInfoViewModel::SetDisplayName(const FText& NewName)
{
    if (!DisplayName.EqualTo(NewName))
    {
        DisplayName = NewName;
        UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(DisplayName);
    }
}

void UTerTargetInfoViewModel::SetHealth(float NewHealth, float NewMaxHealth)
{
    const float SafeMaxHealth = FMath::Max(1.0f, NewMaxHealth);
    UE_MVVM_SET_PROPERTY_VALUE(MaxHealth, SafeMaxHealth);
    UE_MVVM_SET_PROPERTY_VALUE(Health, FMath::Clamp(NewHealth, 0.0f, SafeMaxHealth));
}

void UTerTargetInfoViewModel::SetArmorList(const TArray<FTerTargetArmorBinding>& NewArmors)
{
    ArmorViewModels.Reset(NewArmors.Num());
    for (int32 Index = 0; Index < NewArmors.Num(); ++Index)
    {
        UTerArmorInfoViewModel* ArmorViewModel = NewObject<UTerArmorInfoViewModel>(this);
        ArmorViewModel->Initialize(SourceComponent.Get(), Index, &NewArmors[Index]);
        ArmorViewModels.Add(ArmorViewModel);
    }
    UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(ArmorViewModels);
    RefreshShieldCounts();
}

void UTerTargetInfoViewModel::SetArmorData(int32 ArmorIndex, const FTerTargetArmorBinding* Armor)
{
    if (!ArmorViewModels.IsValidIndex(ArmorIndex))
    {
        return;
    }
    ArmorViewModels[ArmorIndex]->Initialize(SourceComponent.Get(), ArmorIndex, Armor);
    RefreshShieldCounts();
}

AActor* UTerTargetInfoViewModel::GetTargetActor() const
{
    const UTerTargetInfoComponent* Source = SourceComponent.Get();
    return Source ? Source->GetOwner() : nullptr;
}

bool UTerTargetInfoViewModel::GetWorldBounds(FVector& Min, FVector& Max)
{
    if (UTerTargetInfoComponent* Source = SourceComponent.Get())
    {
        return Source->GetWorldBounds(Min, Max);
    }
    Min = FVector::ZeroVector;
    Max = FVector::ZeroVector;
    return false;
}

void UTerTargetInfoViewModel::RefreshShieldCounts()
{
    int32 Skill = 0;
    int32 Hard = 0;
    int32 Weak = 0;
    for (const UTerArmorInfoViewModel* Armor : ArmorViewModels)
    {
        if (!Armor) continue;
        for (const UTerArmorShieldViewModel* Shield : Armor->Shields)
        {
            if (!Shield || Shield->bBroken) continue;
            if (Shield->ArmorType == ETerArmorShieldType::SkillShield) ++Skill;
            else if (Shield->ArmorType == ETerArmorShieldType::HardShield) ++Hard;
            else if (Shield->ArmorType == ETerArmorShieldType::WeakShield) ++Weak;
        }
    }
    UE_MVVM_SET_PROPERTY_VALUE(SkillShieldCount, Skill);
    UE_MVVM_SET_PROPERTY_VALUE(HardShieldCount, Hard);
    UE_MVVM_SET_PROPERTY_VALUE(WeakShieldCount, Weak);
}
