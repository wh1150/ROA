#pragma once

#include "CoreMinimal.h"
#include "Boss/TerBossArmorComponent.h"
#include "MVVMViewModelBase.h"
#include "TerTargetInfoViewModel.generated.h"

class AActor;
class UAbilitySystemComponent;
class UMeshComponent;
class UTerArmorInfoViewModel;
struct FComponentReference;
struct FOnAttributeChangeData;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FTerTargetInfoChanged);

UCLASS(BlueprintType)
class TERGAME_API UTerTargetInfoViewModel : public UMVVMViewModelBase
{
    GENERATED_BODY()

public:
    // --- 대상 ASC의 등급 태그. 초기화 때 읽고 BP의 등급별 표시 정책에 사용한다.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Target|Data")
    FGameplayTag TargetRankTag;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Target|Data")
    FText DisplayName;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Target|Combat")
    float Health = 0.0f;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Target|Combat")
    float MaxHealth = 1.0f;

    // --- 현재 체력 / 최대 체력의 0~1 비율. ProgressBar의 Percent에 직접 바인딩한다.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Target|Combat")
    float HealthPercent = 0.0f;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Target|Armor")
    TArray<TObjectPtr<UTerArmorInfoViewModel>> ArmorViewModels;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Target|Armor")
    float TotalArmor = 0.0f;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Target|Armor")
    float MaxTotalArmor = 0.0f;

    // --- 모든 부위의 현재 아머 합계를 최대 아머 합계로 나눈 비율이다.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Target|Armor")
    float TotalArmorPercent = 0.0f;

    // --- 현재 락온 부위의 아머 ID. 선택 없는 몸체 중심에서는 None이다.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Target|Armor")
    FName SelectedArmorEntryId;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Target|Armor",
        meta=(DeprecatedProperty, DeprecationMessage="Compatibility only; always zero. Use per-entry gauge fields."))
    int32 SkillShieldCount = 0;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Target|Armor",
        meta=(DeprecatedProperty, DeprecationMessage="Compatibility only; always zero. Use per-entry gauge fields."))
    int32 HardShieldCount = 0;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Target|Armor",
        meta=(DeprecatedProperty, DeprecationMessage="Compatibility only; always zero. Use per-entry gauge fields."))
    int32 WeakShieldCount = 0;

    // --- BP View Binding에서 복호화 표시 함수에 전달하는 원문이다.
    UFUNCTION(BlueprintPure, FieldNotify, Category="Target|Data")
    FText GetHealthText() const;

    UFUNCTION(BlueprintPure, FieldNotify, Category="Target|Data")
    FText GetMarkerSummary() const;

    UFUNCTION(BlueprintPure, FieldNotify, Category="Target|Data")
    FText GetShieldSummary() const;

    UPROPERTY(BlueprintAssignable, Category = "Target|Events")
    FTerTargetInfoChanged OnInfoChanged;

    UPROPERTY(BlueprintAssignable, Category = "Target|Events")
    FTerTargetInfoChanged OnArmorListChanged;

    static UTerTargetInfoViewModel* CreateFromActor(UObject* Outer, AActor* Target,
        const FText& NewDisplayName, const TArray<FComponentReference>& MeshReferences);
    void Initialize(AActor* Target, UBossArmorComponent* Armor,
        const FText& NewDisplayName, const TArray<UMeshComponent*>& Meshes);
    void SetDisplayName(const FText& NewName);
    void SetHealth(float NewHealth, float NewMaxHealth);
    void RebuildArmorList();
    void SetSelectedArmorEntryId(FName EntryId);

    UFUNCTION(BlueprintPure, Category = "Target|Source")
    AActor* GetTargetActor() const { return TargetActor.Get(); }

    UFUNCTION(BlueprintCallable, Category = "Target|Bounds")
    bool GetWorldBounds(FVector& Min, FVector& Max);

    const TArray<TWeakObjectPtr<UMeshComponent>>& GetTrackedMeshes() const
    {
        return TrackedMeshes;
    }

    UBossArmorComponent* GetArmorComponent() const { return ArmorComponent.Get(); }

protected:
    virtual void BeginDestroy() override;

private:
    UFUNCTION()
    void HandleArmorEntryChanged(FName EntryId, float CurrentArmor, float MaxArmor);

    void BindHealthSource(AActor* Target);
    void UnbindHealthSource();
    void HandleHealthAttributeChanged(const FOnAttributeChangeData& Data);
    bool RefreshShieldCounts();
    bool RefreshTotalArmor();

    UPROPERTY(Transient)
    TWeakObjectPtr<AActor> TargetActor;

    UPROPERTY(Transient)
    TWeakObjectPtr<UBossArmorComponent> ArmorComponent;

    UPROPERTY(Transient)
    TWeakObjectPtr<UAbilitySystemComponent> AbilitySystemComponent;

    TArray<TWeakObjectPtr<UMeshComponent>> TrackedMeshes;
    FDelegateHandle HealthChangedHandle;
    FDelegateHandle MaxHealthChangedHandle;
};
