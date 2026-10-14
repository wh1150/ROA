#include "UI/Viewmodel/TerArmorInfoViewModel.h"

#include "Boss/TerBossArmorComponent.h"
#include "Player/Component/TerLockOnComponent.h"
#include "UI/Viewmodel/TerTargetInfoViewModel.h"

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

    Shields.Reset();
    const auto AddShields = [this](ETerArmorShieldType Type, int32 Count)
    {
        for (int32 Index = 0; Index < FMath::Max(0, Count); ++Index)
        {
            UTerArmorShieldViewModel* Shield = NewObject<UTerArmorShieldViewModel>(this);
            Shield->Initialize(Type);
            Shields.Add(Shield);
        }
    };
    AddShields(ETerArmorShieldType::SkillShield, State.SpecialArmor);
    AddShields(ETerArmorShieldType::HardShield, State.StrongArmor);
    AddShields(ETerArmorShieldType::WeakShield, State.WeakArmor);
    UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Shields);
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
