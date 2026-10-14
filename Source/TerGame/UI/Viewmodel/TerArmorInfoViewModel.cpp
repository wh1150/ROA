#include "UI/Viewmodel/TerArmorInfoViewModel.h"

#include "UI/TargetInfo/TerTargetInfoComponent.h"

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

void UTerArmorInfoViewModel::Initialize(UTerTargetInfoComponent* Source, int32 Index,
    const FTerTargetArmorBinding* Armor)
{
    SourceComponent = Source;
    ArmorIndex = Index;
    SetArmorData(Armor);
}

void UTerArmorInfoViewModel::SetArmorData(const FTerTargetArmorBinding* Armor)
{
    const FText Name = Armor ? Armor->DisplayName : FText::GetEmpty();
    if (!DisplayName.EqualTo(Name))
    {
        DisplayName = Name;
        UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(DisplayName);
    }
    if (!Armor)
    {
        Shields.Reset();
        UE_MVVM_BROADCAST_FIELD_VALUE_CHANGED(Shields);
        return;
    }
    bool bListChanged = false;
    const ETerArmorShieldType Order[] = { ETerArmorShieldType::SkillShield,
        ETerArmorShieldType::HardShield, ETerArmorShieldType::WeakShield };
    for (ETerArmorShieldType Type : Order)
    {
        int32 DesiredCount = 0;
        for (const FTerArmorShieldValue& Value : Armor->Shields)
        {
            if (Value.ArmorType == Type)
            {
                DesiredCount += FMath::Max(0, Value.ShieldValue);
            }
        }
        TArray<UTerArmorShieldViewModel*> Active;
        for (UTerArmorShieldViewModel* Shield : Shields)
        {
            if (Shield->ArmorType == Type && !Shield->bBroken)
            {
                Active.Add(Shield);
            }
        }
        for (int32 Index = DesiredCount; Index < Active.Num(); ++Index)
        {
            Active[Index]->BreakShield();
        }
        for (int32 Index = Active.Num(); Index < DesiredCount; ++Index)
        {
            UTerArmorShieldViewModel* Shield = NewObject<UTerArmorShieldViewModel>(this);
            Shield->Initialize(Type);
            Shields.Add(Shield);
            bListChanged = true;
        }
    }
    if (bListChanged)
    {
        // enum 선언 순서의 역순이 요구된 Skill → Hard → Weak 순서다.
        Shields.StableSort([](const UTerArmorShieldViewModel& A,
            const UTerArmorShieldViewModel& B)
        {
            return uint8(A.ArmorType) > uint8(B.ArmorType);
        });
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
    const UTerTargetInfoComponent* Source = SourceComponent.Get();
    return Source ? Source->GetOwner() : nullptr;
}

bool UTerArmorInfoViewModel::GetWorldBounds(FVector& Min, FVector& Max)
{
    if (UTerTargetInfoComponent* Source = SourceComponent.Get())
    {
        return Source->GetArmorWorldBounds(ArmorIndex, Min, Max);
    }
    Min = FVector::ZeroVector;
    Max = FVector::ZeroVector;
    return false;
}
