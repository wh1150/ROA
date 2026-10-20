#pragma once

#include "CoreMinimal.h"
#include "TerArmorShieldTypes.generated.h"

// ---------------- Armor 쉴드 데이터 ----------------
UENUM(BlueprintType, meta=(Deprecated, DeprecationMessage="Compatibility only; armor uses a float gauge."))
enum class ETerArmorShieldType : uint8
{
    WeakShield,
    HardShield,
    SkillShield
};

USTRUCT(BlueprintType)
struct FTerArmorShieldValue
{
    GENERATED_BODY()

    FTerArmorShieldValue() = default;
    FTerArmorShieldValue(ETerArmorShieldType Type, int32 Value)
        : ArmorType(Type), ShieldValue(Value)
    {
    }

    // --- BP: 표시할 쉴드 타입. 표시 순서는 Skill → Hard → Weak로 고정됩니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Armor|Shield")
    ETerArmorShieldType ArmorType = ETerArmorShieldType::WeakShield;

    // --- BP: 이 타입의 남은 쉴드 아이콘 개수입니다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Armor|Shield", meta = (ClampMin = "0"))
    int32 ShieldValue = 1;
};
