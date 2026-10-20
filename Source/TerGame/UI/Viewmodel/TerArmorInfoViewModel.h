#pragma once

#include "CoreMinimal.h"
#include "MVVMViewModelBase.h"
#include "UI/TargetInfo/TerArmorShieldTypes.h"
#include "TerArmorInfoViewModel.generated.h"

struct FBossArmorEntryState;
class AActor;
class UTerTargetInfoViewModel;

// --- 한 쉴드 아이콘의 표시 상태. UI 에셋은 View에서 선택한다.
UCLASS(BlueprintType, meta=(DeprecatedNode, DeprecationMessage="Use armor gauge CurrentArmor/MaxArmor/Ratio instead."))
class TERGAME_API UTerArmorShieldViewModel : public UMVVMViewModelBase
{
    GENERATED_BODY()

public:
    // --- 속성 --------------------------------------------------------------------------------------
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Armor|Shield")
    ETerArmorShieldType ArmorType = ETerArmorShieldType::WeakShield;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Armor|Shield")
    FLinearColor ShieldColor = FLinearColor::White;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Armor|Shield")
    bool bBroken = false;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Armor|Shield")
    float DissolveAmount = 0.0f;

    // --- 함수 --------------------------------------------------------------------------------------
    void Initialize(ETerArmorShieldType Type);
    // --- View에서 지정한 BP 색상을 FieldNotify 데이터에 반영한다.
    void SetShieldColor(const FLinearColor& Color);
    void BreakShield();
    bool AdvanceDissolve(float DeltaTime, float Duration);
};

// --- TargetVM이 소유하고 Armor HUD에 주입하는 장갑 엔트리 표시 모델.
UCLASS(BlueprintType)
class TERGAME_API UTerArmorInfoViewModel : public UMVVMViewModelBase
{
    GENERATED_BODY()

public:
    // --- 속성 --------------------------------------------------------------------------------------
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Armor|Data")
    FName EntryId;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Armor|Data")
    FText DisplayName;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Armor|Shield",
        meta=(DeprecatedProperty, DeprecationMessage="Compatibility only; always empty. Use armor gauge fields."))
    TArray<TObjectPtr<UTerArmorShieldViewModel>> Shields;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Armor|Data")
    float CurrentArmor = 0.0f;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Armor|Data")
    float MaxArmor = 0.0f;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Armor|Data")
    float Ratio = 0.0f;

    // True when the gauge reaches zero.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Armor|Shield")
    bool bDepleted = false;

    // --- 함수 --------------------------------------------------------------------------------------
    // --- 초기 엔트리 상태를 표시하고 R3 실시간 비교 갱신의 기준을 만든다.
    void Initialize(UTerTargetInfoViewModel* Target,
        const FBossArmorEntryState& State);
    // Refresh gauge fields and depletion state.
    void SetArmorData(const FBossArmorEntryState& State);
    // Deprecated widget compatibility; the icon list stays empty.
    void AdvanceDissolve(float DeltaTime, float Duration);

    UFUNCTION(BlueprintPure, Category = "Armor|Source")
    AActor* GetTargetActor() const;

    UFUNCTION(BlueprintCallable, Category = "Armor|Bounds")
    bool GetWorldBounds(FVector& Min, FVector& Max);

    UFUNCTION(BlueprintCallable, Category = "Armor|Bounds")
    bool TryGetLeaderWorldLocation(FVector& OutLocation) const;

private:
    UPROPERTY(Transient)
    TWeakObjectPtr<UTerTargetInfoViewModel> TargetViewModel;
};
