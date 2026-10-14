#include "UI/Viewmodel/TerTargetInfoViewModel.h"

#include "Boss/TerBossArmorComponent.h"
#include "Player/Component/TerLockOnComponent.h"
#include "UI/Viewmodel/TerArmorInfoViewModel.h"

void UTerTargetInfoViewModel::Initialize(AActor* Target, UBossArmorComponent* Armor,
    const FText& NewDisplayName, float NewHealth, float NewMaxHealth,
    const TArray<UMeshComponent*>& Meshes)
{
    if (UBossArmorComponent* PreviousArmor = ArmorComponent.Get())
    {
        PreviousArmor->OnArmorEntryChanged.RemoveDynamic(this, &ThisClass::HandleArmorEntryChanged);
    }
    TargetActor = Target;
    ArmorComponent = Armor;
    if (Armor)
    {
        Armor->OnArmorEntryChanged.AddUniqueDynamic(this, &ThisClass::HandleArmorEntryChanged);
    }
    TrackedMeshes.Reset(Meshes.Num());
    for (UMeshComponent* Mesh : Meshes)
    {
        TrackedMeshes.Add(Mesh);
    }
    SetDisplayName(NewDisplayName);
    SetHealth(NewHealth, NewMaxHealth);
    RebuildArmorList();
}

void UTerTargetInfoViewModel::SetDisplayName(const FText& NewName)
{
    if (!DisplayName.EqualTo(NewName))
    {
        DisplayName = NewName;
        UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(DisplayName);
        OnInfoChanged.Broadcast();
    }
}

void UTerTargetInfoViewModel::SetHealth(float NewHealth, float NewMaxHealth)
{
    const float SafeMaxHealth = FMath::Max(1.0f, NewMaxHealth);
    const float SafeHealth = FMath::Clamp(NewHealth, 0.0f, SafeMaxHealth);
    const bool bChanged = !FMath::IsNearlyEqual(MaxHealth, SafeMaxHealth)
        || !FMath::IsNearlyEqual(Health, SafeHealth);
    UE_MVVM_SET_PROPERTY_VALUE(MaxHealth, SafeMaxHealth);
    UE_MVVM_SET_PROPERTY_VALUE(Health, SafeHealth);
    if (bChanged)
    {
        OnInfoChanged.Broadcast();
    }
}

void UTerTargetInfoViewModel::RebuildArmorList()
{
    ArmorViewModels.Reset();
    if (UBossArmorComponent* Armor = ArmorComponent.Get())
    {
        for (const FBossArmorEntryState& State : Armor->GetArmorEntryStates())
        {
            if (!State.bValid)
            {
                continue;
            }
            UTerArmorInfoViewModel* ArmorViewModel = NewObject<UTerArmorInfoViewModel>(this);
            ArmorViewModel->Initialize(this, State);
            ArmorViewModels.Add(ArmorViewModel);
        }
    }
    UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(ArmorViewModels);
    RefreshShieldCounts();
    OnArmorListChanged.Broadcast();
}

void UTerTargetInfoViewModel::HandleArmorEntryChanged(
    const FName EntryId, const EBossArmorType ArmorType, const int32 Remaining)
{
    (void)ArmorType;
    (void)Remaining;

    UBossArmorComponent* Armor = ArmorComponent.Get();
    if (!Armor)
    {
        return;
    }

    UTerArmorInfoViewModel* MatchingViewModel = nullptr;
    for (UTerArmorInfoViewModel* ArmorViewModel : ArmorViewModels)
    {
        if (ArmorViewModel && ArmorViewModel->EntryId == EntryId)
        {
            MatchingViewModel = ArmorViewModel;
            break;
        }
    }
    if (!MatchingViewModel)
    {
        return;
    }

    FBossArmorEntryState State;
    if (!Armor->GetArmorEntryState(EntryId, State) || !State.bValid)
    {
        return;
    }

    MatchingViewModel->SetArmorData(State);
    if (RefreshShieldCounts())
    {
        OnInfoChanged.Broadcast();
    }
}

bool UTerTargetInfoViewModel::GetWorldBounds(FVector& Min, FVector& Max)
{
    return UTerLockOnComponent::CalculateTargetWorldBounds(
        TargetActor.Get(), TrackedMeshes, Min, Max);
}

bool UTerTargetInfoViewModel::RefreshShieldCounts()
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
    const bool bChanged = SkillShieldCount != Skill
        || HardShieldCount != Hard
        || WeakShieldCount != Weak;
    UE_MVVM_SET_PROPERTY_VALUE(SkillShieldCount, Skill);
    UE_MVVM_SET_PROPERTY_VALUE(HardShieldCount, Hard);
    UE_MVVM_SET_PROPERTY_VALUE(WeakShieldCount, Weak);
    return bChanged;
}

void UTerTargetInfoViewModel::BeginDestroy()
{
    if (UBossArmorComponent* Armor = ArmorComponent.Get())
    {
        Armor->OnArmorEntryChanged.RemoveDynamic(this, &ThisClass::HandleArmorEntryChanged);
    }
    Super::BeginDestroy();
}
