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

    SetArmorData(State);
}

void UTerArmorInfoViewModel::SetArmorData(const FBossArmorEntryState& State)
{
    const float NewMax = FMath::IsFinite(State.MaxArmor) ? FMath::Max(0.0f, State.MaxArmor) : 0.0f;
    const float NewCurrent = FMath::IsFinite(State.CurrentArmor)
        ? FMath::Clamp(State.CurrentArmor, 0.0f, NewMax) : 0.0f;
    const bool bValueChanged = CurrentArmor != NewCurrent || MaxArmor != NewMax;
    UE_MVVM_SET_PROPERTY_VALUE(CurrentArmor, NewCurrent);
    UE_MVVM_SET_PROPERTY_VALUE(MaxArmor, NewMax);
    UE_MVVM_SET_PROPERTY_VALUE(Ratio, NewMax > 0.0f ? NewCurrent / NewMax : 0.0f);
    UE_MVVM_SET_PROPERTY_VALUE(bDepleted, NewCurrent == 0.0f);
    UE_MVVM_SET_PROPERTY_VALUE(GaugeCellCount, FMath::CeilToInt(NewMax / ArmorPerCell));
    if (bValueChanged)
    {
        UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(GetArmorText);
    }
    if (!Shields.IsEmpty())
    {
        Shields.Reset();
        UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Shields);
    }
}

FText UTerArmorInfoViewModel::GetArmorText() const
{
    return FText::Format(NSLOCTEXT("TerTargetInfo", "ArmorValue", "{0} / {1}"),
        FText::AsNumber(CurrentArmor), FText::AsNumber(MaxArmor));
}

void UTerArmorInfoViewModel::SetArmorPerCell(float Value)
{
    const float NewValue = FMath::IsFinite(Value) ? FMath::Max(1.0f, Value) : 100.0f;
    UE_MVVM_SET_PROPERTY_VALUE(ArmorPerCell, NewValue);
    UE_MVVM_SET_PROPERTY_VALUE(GaugeCellCount, FMath::CeilToInt(MaxArmor / NewValue));
}

float UTerArmorInfoViewModel::GetGaugeCellFillRatio(int32 CellIndex) const
{
    if (CellIndex < 0 || CellIndex >= GaugeCellCount) return 0.0f;
    return FMath::Clamp((CurrentArmor - CellIndex * ArmorPerCell) / ArmorPerCell, 0.0f, 1.0f);
}

void UTerArmorInfoViewModel::AdvanceDissolve(float DeltaTime, float Duration)
{
    // Deprecated widget compatibility: no shield icons are generated.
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
