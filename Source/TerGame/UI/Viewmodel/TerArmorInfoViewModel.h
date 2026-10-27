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

    // --- 한 칸이 나타내는 아머 수치. 최소 1이며 BP에서 SetArmorPerCell로 변경한다.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Armor|Gauge")
    float ArmorPerCell = 100.0f;

    // --- 최대 아머 기준 칸 수. 피해를 받아도 빈 칸의 자리와 전체 게이지 길이는 유지한다.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Armor|Gauge")
    int32 GaugeCellCount = 0;

    // True when the gauge reaches zero.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Armor|Shield")
    bool bDepleted = false;

    // --- BP View Binding에서 복호화 표시 함수로 전달할 현재 / 최대 아머 원문이다.
    UFUNCTION(BlueprintPure, FieldNotify, Category="Armor|Data")
    FText GetArmorText() const;

    // --- 함수 --------------------------------------------------------------------------------------
    // --- 초기 엔트리 상태를 표시하고 R3 실시간 비교 갱신의 기준을 만든다.
    void Initialize(UTerTargetInfoViewModel* Target,
        const FBossArmorEntryState& State);
    // Refresh gauge fields and depletion state.
    void SetArmorData(const FBossArmorEntryState& State);

    // --- 표시 단위만 변경하며 실제 게임플레이 아머 수치는 수정하지 않는다.
    UFUNCTION(BlueprintCallable, Category = "Armor|Gauge")
    void SetArmorPerCell(float Value);

    // --- 왼쪽부터 0 기반 인덱스. 반환값 0~1을 아이콘 MID의 FillRatio에 전달한다.
    UFUNCTION(BlueprintPure, Category = "Armor|Gauge")
    float GetGaugeCellFillRatio(int32 CellIndex) const;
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
