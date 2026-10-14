#pragma once

#include "CoreMinimal.h"
#include "MVVMViewModelBase.h"
#include "TerTargetInfoViewModel.generated.h"

class AActor;
class UTerArmorInfoViewModel;
class UTerTargetInfoComponent;
struct FTerTargetArmorBinding;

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

    void Initialize(UTerTargetInfoComponent* Source);
    void SetDisplayName(const FText& NewName);
    void SetHealth(float NewHealth, float NewMaxHealth);
    void SetArmorList(const TArray<FTerTargetArmorBinding>& NewArmors);
    void SetArmorData(int32 ArmorIndex, const FTerTargetArmorBinding* Armor);

    UFUNCTION(BlueprintPure, Category = "Target|Source")
    UTerTargetInfoComponent* GetSourceComponent() const { return SourceComponent.Get(); }

    UFUNCTION(BlueprintPure, Category = "Target|Source")
    AActor* GetTargetActor() const;

    UFUNCTION(BlueprintCallable, Category = "Target|Bounds")
    bool GetWorldBounds(FVector& Min, FVector& Max);

private:
    void RefreshShieldCounts();

    UPROPERTY(Transient)
    TWeakObjectPtr<UTerTargetInfoComponent> SourceComponent;
};
