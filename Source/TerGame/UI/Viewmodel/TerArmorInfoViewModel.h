#pragma once

#include "CoreMinimal.h"
#include "MVVMViewModelBase.h"
#include "UI/TargetInfo/TerArmorShieldTypes.h"
#include "TerArmorInfoViewModel.generated.h"

struct FBossArmorEntryState;
enum class EBossArmorType : uint8;
class AActor;
class UTerTargetInfoViewModel;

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

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Armor|Shield")
    TArray<TObjectPtr<UTerArmorShieldViewModel>> Shields;

    // --- 모든 종류의 남은 쉴드가 0인 상태. 디졸브 중인 깨진 아이콘은 남은 쉴드로 세지 않는다.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Armor|Shield")
    bool bDepleted = false;

    // --- 함수 --------------------------------------------------------------------------------------
    // --- 초기 엔트리 상태를 표시하고 R3 실시간 비교 갱신의 기준을 만든다.
    void Initialize(UTerTargetInfoViewModel* Target,
        const FBossArmorEntryState& State);
    // --- 현재 엔트리 상태와 비교해 감소분은 파괴하고 증가분은 새 아이콘으로 추가한다.
    void SetArmorData(const FBossArmorEntryState& State);
    // --- 깨진 아이콘만 갱신하고 디졸브가 끝난 항목을 제거한다.
    void AdvanceDissolve(float DeltaTime, float Duration);

    UFUNCTION(BlueprintPure, Category = "Armor|Source")
    AActor* GetTargetActor() const;

    UFUNCTION(BlueprintCallable, Category = "Armor|Bounds")
    bool GetWorldBounds(FVector& Min, FVector& Max);

    UFUNCTION(BlueprintCallable, Category = "Armor|Bounds")
    bool TryGetLeaderWorldLocation(FVector& OutLocation) const;

private:
    // --- 게임 장갑 타입을 HUD 쉴드 타입으로 변환하고 표시 순서를 계산한다.
    static bool TryMapArmorType(EBossArmorType ArmorType, ETerArmorShieldType& OutShieldType);
    static int32 GetRemainingArmor(const FBossArmorEntryState& State, EBossArmorType ArmorType);
    static int32 GetShieldOrder(ETerArmorShieldType ShieldType);

    UPROPERTY(Transient)
    TWeakObjectPtr<UTerTargetInfoViewModel> TargetViewModel;
};
