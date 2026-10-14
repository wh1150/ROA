#pragma once

#include "CoreMinimal.h"
#include "MVVMViewModelBase.h"
#include "UI/TargetInfo/TerArmorShieldTypes.h"
#include "TerArmorInfoViewModel.generated.h"

struct FTerTargetArmorBinding;
class AActor;
class UTerTargetInfoComponent;

// --- 한 쉴드 아이콘의 표시 상태. UI 에셋은 View에서 선택한다.
UCLASS(BlueprintType)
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

// --- TargetInfoComponent가 소유하고 Armor HUD에 주입하는 표시 모델.
UCLASS(BlueprintType)
class TERGAME_API UTerArmorInfoViewModel : public UMVVMViewModelBase
{
    GENERATED_BODY()

public:
    // --- 속성 --------------------------------------------------------------------------------------
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Armor|Data")
    FText DisplayName;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Armor|Shield")
    TArray<TObjectPtr<UTerArmorShieldViewModel>> Shields;

    // --- 함수 --------------------------------------------------------------------------------------
    // --- 초기 데이터는 바로 표시하고, 이후 개수 감소만 파괴 연출로 전환한다.
    void SetArmorData(const FTerTargetArmorBinding* Armor);
    void Initialize(UTerTargetInfoComponent* Source, int32 Index,
        const FTerTargetArmorBinding* Armor);
    // --- 깨진 아이콘만 갱신하고 디졸브가 끝난 항목을 제거한다.
    void AdvanceDissolve(float DeltaTime, float Duration);

    UFUNCTION(BlueprintPure, Category = "Armor|Source")
    UTerTargetInfoComponent* GetSourceComponent() const { return SourceComponent.Get(); }

    UFUNCTION(BlueprintPure, Category = "Armor|Source")
    AActor* GetTargetActor() const;

    UFUNCTION(BlueprintCallable, Category = "Armor|Bounds")
    bool GetWorldBounds(FVector& Min, FVector& Max);

private:
    UPROPERTY(Transient)
    TWeakObjectPtr<UTerTargetInfoComponent> SourceComponent;

    int32 ArmorIndex = INDEX_NONE;
};
