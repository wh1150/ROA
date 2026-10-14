#include "UI/Viewmodel/TerArmorInfoViewModel.h"

#include "Boss/TerBossArmorComponent.h"
#include "Player/Component/TerLockOnComponent.h"
#include "UI/Viewmodel/TerTargetInfoViewModel.h"

namespace TerArmorInfoViewModelPrivate
{
    bool TryMapArmorType(const EBossArmorType ArmorType, ETerArmorShieldType& OutShieldType)
    {
        switch (ArmorType)
        {
        case EBossArmorType::Weak:
            OutShieldType = ETerArmorShieldType::WeakShield;
            return true;
        case EBossArmorType::Strong:
            OutShieldType = ETerArmorShieldType::HardShield;
            return true;
        case EBossArmorType::Special:
            OutShieldType = ETerArmorShieldType::SkillShield;
            return true;
        default:
            return false;
        }
    }

    int32 GetRemainingArmor(const FBossArmorEntryState& State, const EBossArmorType ArmorType)
    {
        switch (ArmorType)
        {
        case EBossArmorType::Weak:
            return State.WeakArmor;
        case EBossArmorType::Strong:
            return State.StrongArmor;
        case EBossArmorType::Special:
            return State.SpecialArmor;
        default:
            return 0;
        }
    }

    int32 GetShieldOrder(const ETerArmorShieldType ShieldType)
    {
        switch (ShieldType)
        {
        case ETerArmorShieldType::SkillShield:
            return 0;
        case ETerArmorShieldType::HardShield:
            return 1;
        case ETerArmorShieldType::WeakShield:
            return 2;
        default:
            return MAX_int32;
        }
    }
}

// ---------------- 쉴드 아이콘 상태 ----------------

void UTerArmorShieldViewModel::Initialize(ETerArmorShieldType Type)
{
    UE_MVVM_SET_PROPERTY_VALUE(ArmorType, Type);
    const FColor Color = Type == ETerArmorShieldType::HardShield ? FColor(172, 21, 33, 255)
        : Type == ETerArmorShieldType::SkillShield ? FColor(160, 0, 248, 255)
        : FColor(56, 183, 248, 255);
    UE_MVVM_SET_PROPERTY_VALUE(ShieldColor, FLinearColor::FromSRGBColor(Color));
}

void UTerArmorShieldViewModel::SetShieldColor(const FLinearColor& Color)
{
    UE_MVVM_SET_PROPERTY_VALUE(ShieldColor, Color);
}

void UTerArmorShieldViewModel::BreakShield()
{
    UE_MVVM_SET_PROPERTY_VALUE(bBroken, true);
}

bool UTerArmorShieldViewModel::AdvanceDissolve(float DeltaTime, float Duration)
{
    if (!bBroken) return false;
    const float Progress = Duration > 0.0f
        ? FMath::Min(1.0f, DissolveAmount + FMath::Max(0.0f, DeltaTime) / Duration) : 1.0f;
    UE_MVVM_SET_PROPERTY_VALUE(DissolveAmount, Progress);
    return Progress >= 1.0f;
}

// ---------------- Armor 표시 데이터 ----------------

void UTerArmorInfoViewModel::Initialize(UTerTargetInfoViewModel* Target,
    const FBossArmorEntryState& State)
{
    TargetViewModel = Target;
    UE_MVVM_SET_PROPERTY_VALUE(EntryId, State.EntryId);
    if (!DisplayName.EqualTo(State.DisplayName))
    {
        DisplayName = State.DisplayName;
        UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(DisplayName);
    }

    SetArmorData(State);
}

void UTerArmorInfoViewModel::SetArmorData(const FBossArmorEntryState& State)
{
    bool bListChanged = false;
    constexpr EBossArmorType OrderedArmorTypes[] =
    {
        EBossArmorType::Special,
        EBossArmorType::Strong,
        EBossArmorType::Weak
    };

    for (const EBossArmorType ArmorType : OrderedArmorTypes)
    {
        ETerArmorShieldType ShieldType;
        if (!TerArmorInfoViewModelPrivate::TryMapArmorType(ArmorType, ShieldType))
        {
            continue;
        }

        const int32 TargetCount = FMath::Max(0,
            TerArmorInfoViewModelPrivate::GetRemainingArmor(State, ArmorType));
        int32 CurrentCount = 0;
        for (const UTerArmorShieldViewModel* Shield : Shields)
        {
            if (Shield && Shield->ArmorType == ShieldType && !Shield->bBroken)
            {
                ++CurrentCount;
            }
        }

        int32 BreakCount = CurrentCount - TargetCount;
        for (int32 Index = Shields.Num() - 1; Index >= 0 && BreakCount > 0; --Index)
        {
            UTerArmorShieldViewModel* Shield = Shields[Index];
            if (Shield && Shield->ArmorType == ShieldType && !Shield->bBroken)
            {
                Shield->BreakShield();
                --BreakCount;
            }
        }

        const int32 AddCount = TargetCount - CurrentCount;
        if (AddCount > 0)
        {
            int32 InsertIndex = Shields.Num();
            for (int32 Index = 0; Index < Shields.Num(); ++Index)
            {
                const UTerArmorShieldViewModel* Shield = Shields[Index];
                if (Shield && TerArmorInfoViewModelPrivate::GetShieldOrder(Shield->ArmorType)
                    > TerArmorInfoViewModelPrivate::GetShieldOrder(ShieldType))
                {
                    InsertIndex = Index;
                    break;
                }
            }
            for (int32 Index = 0; Index < AddCount; ++Index)
            {
                UTerArmorShieldViewModel* Shield = NewObject<UTerArmorShieldViewModel>(this);
                Shield->Initialize(ShieldType);
                Shields.Insert(Shield, InsertIndex++);
            }
            bListChanged = true;
        }
    }

    if (bListChanged)
    {
        UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Shields);
    }
}

void UTerArmorInfoViewModel::AdvanceDissolve(float DeltaTime, float Duration)
{
    // 한 번의 안정적 압축으로 완료된 아이콘만 제거하고, 목록 변경은 한 번 통지한다.
    const int32 Removed = Shields.RemoveAll([DeltaTime, Duration](UTerArmorShieldViewModel* Shield)
    {
        return Shield->AdvanceDissolve(DeltaTime, Duration);
    });
    if (Removed > 0)
    {
        UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Shields);
    }
}

AActor* UTerArmorInfoViewModel::GetTargetActor() const
{
    const UTerTargetInfoViewModel* Target = TargetViewModel.Get();
    return Target ? Target->GetTargetActor() : nullptr;
}

bool UTerArmorInfoViewModel::GetWorldBounds(FVector& Min, FVector& Max)
{
    UTerTargetInfoViewModel* Target = TargetViewModel.Get();
    return Target && UTerLockOnComponent::CalculateArmorWorldBounds(
        Target->GetTargetActor(), Target->GetTrackedMeshes(),
        Target->GetArmorComponent(), EntryId, Min, Max);
}

bool UTerArmorInfoViewModel::TryGetLeaderWorldLocation(FVector& OutLocation) const
{
    OutLocation = FVector::ZeroVector;
    const UTerTargetInfoViewModel* Target = TargetViewModel.Get();
    return Target && UTerLockOnComponent::CalculateArmorLeaderWorldLocation(
        Target->GetTargetActor(), Target->GetArmorComponent(), EntryId, OutLocation);
}
