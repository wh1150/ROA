#pragma once

#include "CoreMinimal.h"
#include "Boss/TerBossArmorComponent.h"
#include "MVVMViewModelBase.h"
#include "TerTargetInfoViewModel.generated.h"

class AActor;
class UMeshComponent;
class UTerArmorInfoViewModel;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FTerTargetInfoChanged);

UCLASS(BlueprintType)
class TERGAME_API UTerTargetInfoViewModel : public UMVVMViewModelBase
{
    GENERATED_BODY()

public:
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Target|Data")
    FText DisplayName;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Target|Combat")
    float Health = 0.0f;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Target|Combat")
    float MaxHealth = 1.0f;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Target|Armor")
    TArray<TObjectPtr<UTerArmorInfoViewModel>> ArmorViewModels;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Target|Armor")
    int32 SkillShieldCount = 0;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Target|Armor")
    int32 HardShieldCount = 0;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category = "Target|Armor")
    int32 WeakShieldCount = 0;

    UPROPERTY(BlueprintAssignable, Category = "Target|Events")
    FTerTargetInfoChanged OnInfoChanged;

    UPROPERTY(BlueprintAssignable, Category = "Target|Events")
    FTerTargetInfoChanged OnArmorListChanged;

    void Initialize(AActor* Target, UBossArmorComponent* Armor,
        const FText& NewDisplayName, float NewHealth, float NewMaxHealth,
        const TArray<UMeshComponent*>& Meshes);
    void SetDisplayName(const FText& NewName);
    void SetHealth(float NewHealth, float NewMaxHealth);
    void RebuildArmorList();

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
    void HandleArmorEntryChanged(FName EntryId, EBossArmorType ArmorType, int32 Remaining);

    bool RefreshShieldCounts();

    UPROPERTY(Transient)
    TWeakObjectPtr<AActor> TargetActor;

    UPROPERTY(Transient)
    TWeakObjectPtr<UBossArmorComponent> ArmorComponent;

    TArray<TWeakObjectPtr<UMeshComponent>> TrackedMeshes;
};
