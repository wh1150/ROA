#pragma once

#include "MVVMViewModelBase.h"
#include "Items/TerItemActionTypes.h"
#include "Items/TerItemGrade.h"
#include "TerItemEntryViewModel.generated.h"

class APlayerController;
class ATerPlayerState;
class UTerItemInstance;
class UTerItemActionDisplayData;
class UTexture2D;

// --- 세트 단계 제목과 효과를 독립된 줄로 표시한다.
USTRUCT(BlueprintType)
struct TERGAME_API FTerInventorySetEffectLine
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category="Inventory")
    FText Text;

    UPROPERTY(BlueprintReadOnly, Category="Inventory")
    bool bIsEffect = false;

    UPROPERTY(BlueprintReadOnly, Category="Inventory")
    bool bActive = false;

    // --- 세트 단계의 요구 장착 수를 충족했는지 나타낸다.
    UPROPERTY(BlueprintReadOnly, Category="Inventory")
    bool bSatisfied = false;

    bool operator==(const FTerInventorySetEffectLine& Other) const
    {
        return bIsEffect == Other.bIsEffect && bActive == Other.bActive
            && bSatisfied == Other.bSatisfied && Text.EqualTo(Other.Text);
    }
};

// --- 정보 패널의 한 번의 표시 갱신. BP 바인딩이 데이터와 선택 표시를 함께 전달한다.
USTRUCT(BlueprintType)
struct TERGAME_API FTerInventoryModulePresentation
{
    GENERATED_BODY()

    // --- 목록과 정보 카드가 같은 아이템 아이콘을 표시한다.
    UPROPERTY(BlueprintReadOnly, Category="Inventory")
    TSoftObjectPtr<UTexture2D> Icon;

    UPROPERTY(BlueprintReadOnly, Category="Inventory")
    FText Name;

    UPROPERTY(BlueprintReadOnly, Category="Inventory")
    FText Description;

    UPROPERTY(BlueprintReadOnly, Category="Inventory")
    FText Stats;

    UPROPERTY(BlueprintReadOnly, Category="Inventory")
    FText PowerText;

    UPROPERTY(BlueprintReadOnly, Category="Inventory")
    FText SpecialEffectHeading;

    UPROPERTY(BlueprintReadOnly, Category="Inventory")
    TArray<FText> SpecialEffects;

    UPROPERTY(BlueprintReadOnly, Category="Inventory")
    FText EquipmentStatus;

    UPROPERTY(BlueprintReadOnly, Category="Inventory")
    FText SetBonusStatus;

    UPROPERTY(BlueprintReadOnly, Category="Inventory")
    FText ModuleKind;

    UPROPERTY(BlueprintReadOnly, Category="Inventory")
    FText SetEffectHeading;

    UPROPERTY(BlueprintReadOnly, Category="Inventory")
    FText SetEffects;

    UPROPERTY(BlueprintReadOnly, Category="Inventory")
    TArray<FTerInventorySetEffectLine> SetEffectLines;

    UPROPERTY(BlueprintReadOnly, Category="Inventory")
    bool bVisible = false;

    UPROPERTY(BlueprintReadOnly, Category="Inventory")
    bool bEquipped = false;

    UPROPERTY(BlueprintReadOnly, Category="Inventory")
    bool bEquippable = false;
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerItemActionViewData
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category="Item|Action")
    FGameplayTag ActionTag;

    UPROPERTY(BlueprintReadOnly, Category="Item|Action")
    FText DisplayName;

    UPROPERTY(BlueprintReadOnly, Category="Item|Action")
    int32 SortOrder = 0;

    UPROPERTY(BlueprintReadOnly, Category="Item|Action")
    bool bEnabled = false;
};

/** Presentation only. Inventory/Equipment/ASC retain all gameplay state and authority. */
UCLASS(BlueprintType, Blueprintable)
class TERGAME_API UTerItemEntryViewModel : public UMVVMViewModelBase
{
    GENERATED_BODY()

public:
    void Initialize(APlayerController* PlayerController, UTerItemInstance* Item,
        const UTerItemActionDisplayData* DisplayData, bool bShop);

    UFUNCTION(BlueprintCallable, Category="Item|ViewModel")
    void Refresh();

    /** Always queries current availability; do not retain bEnabled between menu interactions. */
    UFUNCTION(BlueprintPure, FieldNotify, Category="Item|Action")
    TArray<FTerItemActionViewData> GetActions() const;

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Item|Action")
    bool RequestAction(FGameplayTag ActionTag);

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Item|Action")
    bool Drop(int32 Quantity = 1);

    /** QuickBar API indices are zero-based (0, 1). */
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Item|Action")
    bool AssignQuickSlot(int32 SlotIndex);

    UFUNCTION(BlueprintCallable, Category="Item|Action")
    bool Sell();

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Item")
    TObjectPtr<UTerItemInstance> ItemInstance;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Item")
    FText DisplayName;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Item")
    FText Description;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Item")
    TSoftObjectPtr<UTexture2D> Icon;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Item")
    int32 Quantity = 0;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Item")
    FGameplayTag Category;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Item")
    ETerItemGrade Grade = ETerItemGrade::Common;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Item")
    FText GradeName;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Item")
    FLinearColor GradeColor = FLinearColor::White;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Item")
    bool bEquipped = false;

    // --- 개별 효과 Fragment가 세트 정의를 참조하는지 나타낸다. 현재 세트 활성 여부와 별개다.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Item|Info")
    bool bHasSetBonus = false;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Item|Equipment")
    bool bEquippedInSelectedSocket = false;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Item|Info")
    TArray<FTerItemInfoRow> InfoRows;

    /** Ready for UTerInventoryModuleInfoWidget::SetModuleInfo's Stats parameter. */
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Item|Info")
    FText InfoText;

private:
    friend class UTerInventoryViewModel;
    friend class UTerEquipmentViewModel;

    void SetSelectedSocketEquipped(bool bEquippedHere)
    {
        UE_MVVM_SET_PROPERTY_VALUE(bEquippedInSelectedSocket, bEquippedHere);
    }

    void InitializeForRefresh(APlayerController* PlayerController, UTerItemInstance* Item,
        const UTerItemActionDisplayData* DisplayData, bool bShop,
        const TSet<UTerItemInstance*>& OwnedItems, const FTerItemInfoContext& InfoContext);
    void RefreshPresentation(ATerPlayerState* PlayerState, const FTerItemInfoContext& InfoContext);
    TArray<FTerItemActionViewData> BuildActions(ATerPlayerState* PlayerState) const;
    TArray<FTerItemActionViewData> LastNotifiedActions;
    ATerPlayerState* GetSourcePlayerState() const;
    bool CanRequestUIAction(FGameplayTag ActionTag) const;

    TWeakObjectPtr<APlayerController> OwnerController;
    TWeakObjectPtr<ATerPlayerState> SourcePlayerState;

    UPROPERTY(Transient)
    TObjectPtr<const UTerItemActionDisplayData> ActionDisplayData;

    // Nested entry refreshes invalidate an older FieldNotify publication.
    uint64 PresentationRevision = 0;
    bool bIsShop = false;
};
