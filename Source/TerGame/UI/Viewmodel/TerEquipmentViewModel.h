#pragma once

#include "GameFramework/GameplayMessageSubsystem.h"
#include "MVVMViewModelBase.h"
#include "Items/Equipment/TerEquipmentTypes.h"
#include "Items/Equipment/TerEquipmentSetTypes.h"
#include "UI/Viewmodel/TerItemEntryViewModel.h"
#include "TerEquipmentViewModel.generated.h"

class APlayerController;
class ATerPlayerState;
class UAbilitySystemComponent;
class UTerItemInstance;
class UTerItemEntryViewModel;
class UTerEquipmentSlotViewModel;
class UTerItemActionDisplayData;
struct FOnAttributeChangeData;
struct FTerEquipmentChangedMessage;
struct FTerInventoryChangedMessage;
struct FTerItemChargeChangedMessage;

UCLASS(BlueprintType, Blueprintable)
class TERGAME_API UTerEquipmentViewModel : public UMVVMViewModelBase
{
    GENERATED_BODY()

public:
    UFUNCTION(BlueprintCallable, Category="Equipment|Source")
    bool StartListening(APlayerController* PlayerController);

    UFUNCTION(BlueprintCallable, Category="Equipment|Source")
    void StopListening();

    UFUNCTION(BlueprintCallable, Category="Equipment")
    void Refresh();

    UFUNCTION(BlueprintCallable, Category="Equipment|Configuration")
    void SetActionDisplayData(const UTerItemActionDisplayData* DisplayData);

    UFUNCTION(BlueprintPure, Category="Equipment")
    UTerEquipmentSlotViewModel* FindSlot(FTerEquipmentSlot Slot) const;

    /** Empty slots are valid selections. Invalid keys leave the current selection unchanged. */
    UFUNCTION(BlueprintCallable, Category="Equipment")
    bool SelectSlot(FTerEquipmentSlot Slot);

    UFUNCTION(BlueprintCallable, Category="Equipment")
    void ClearSelection();

    // --- 아이템 미리보기는 유지하면서 장착 소켓 선택만 해제한다.
    UFUNCTION(BlueprintCallable, Category="Equipment|Selection")
    void ClearSlotSelection();

    // --- 소유한 장비 아이템의 정보를 선택한다. 장착 호환성은 장착 요청에서 검증한다.
    UFUNCTION(BlueprintCallable, Category="Equipment|Selection")
    bool SelectInventoryItem(UTerItemInstance* ItemInstance);

    /** Hook for UI OnCandidateItemSelected. True means accepted, not async load completion. */
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Equipment|Action")
    bool Equip(FTerEquipmentSlot Slot, UTerItemInstance* ItemInstance);

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Equipment|Action")
    bool Unequip(FTerEquipmentSlot Slot);

    UFUNCTION(BlueprintPure, FieldNotify, Category="Equipment")
    TArray<UObject*> GetSlotListItems() const;

    UFUNCTION(BlueprintPure, FieldNotify, Category="Equipment")
    TArray<UObject*> GetCandidateListItems() const;

    // --- 전신샷은 전체 항목 ViewModel, 부위 선택은 호환 후보 ViewModel을 제공한다.
    UFUNCTION(BlueprintPure, FieldNotify, Category="Equipment|Selection")
    TArray<UObject*> GetInventoryListItems() const;

    // --- 선택한 소켓의 장착 정보. 빈 소켓도 선택되면 기본 문구를 표시한다.
    UFUNCTION(BlueprintPure, FieldNotify, Category="Equipment|Presentation")
    FTerInventoryModulePresentation GetEquippedModulePresentation() const;

    // --- 인벤 항목을 클릭/확정했을 때만 표시한다. 탐색 포커스는 표시 조건이 아니다.
    UFUNCTION(BlueprintPure, FieldNotify, Category="Equipment|Presentation")
    FTerInventoryModulePresentation GetSelectedModulePresentation() const;

    // --- 빈 소켓 이름과 설명. BP ViewModel 기본값에서 문구를 편집한다.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Equipment|Presentation")
    FText EmptyModuleName = NSLOCTEXT("TerInventory", "EmptyModuleName", "Module NULL");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Equipment|Presentation")
    FText EmptyModuleDescription = NSLOCTEXT("TerInventory", "EmptyModuleDescription", "No Infomations");

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Equipment")
    TArray<TObjectPtr<UTerEquipmentSlotViewModel>> Slots;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Equipment|Selection")
    bool bHasSelectedSlot = false;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Equipment|Selection")
    FTerEquipmentSlot SelectedSlot;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Equipment|Selection")
    TObjectPtr<UTerItemEntryViewModel> SelectedEquippedItem;

    // --- 인벤토리에서 선택한 장비 정보. 소켓을 바꿔도 유지하며 아이템 제거 시 비운다.
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Equipment|Selection")
    TObjectPtr<UTerItemEntryViewModel> SelectedInventoryItem;

    /** Shared slot compatibility, including items equipped in other cells. No VM power/duplicate eligibility rule. */
    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Equipment|Selection")
    TArray<TObjectPtr<UTerItemEntryViewModel>> Candidates;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Equipment|Power")
    float UsedPower = 0.0f;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Equipment|Power")
    float MaxPower = 0.0f;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Equipment|Sets")
    TArray<FTerEquipmentSetSummary> EquipmentSets;

protected:
    virtual void BeginDestroy() override;

private:
    void RefreshOnce();
    void RefreshItem(UTerItemInstance* Item);
    bool bRefreshing = false;
    bool bRefreshPending = false;
    ATerPlayerState* GetSourcePlayerState() const;
    void RefreshSelection();
    void RefreshInventoryListItems();
    void NotifyModulePresentation();
    FTerInventoryModulePresentation MakeModulePresentation(
        const UTerItemEntryViewModel* Item, bool bVisible) const;
    void RefreshPower();
    void HandleEquipmentChanged(FGameplayTag Channel, const FTerEquipmentChangedMessage& Message);
    void HandleInventoryChanged(FGameplayTag Channel, const FTerInventoryChangedMessage& Message);
    void HandleChargeChanged(FGameplayTag Channel, const FTerItemChargeChangedMessage& Message);
    void HandleMaxPowerChanged(const FOnAttributeChangeData& Data);

    // --- 소스/선택 변경에서 갱신하고 출력 목록이 달라졌을 때만 View Binding에 알린다.
    UPROPERTY(Transient)
    TArray<UObject*> InventoryListItems;

    TWeakObjectPtr<APlayerController> OwnerController;
    TWeakObjectPtr<ATerPlayerState> SourcePlayerState;
    TWeakObjectPtr<UAbilitySystemComponent> BoundAbilitySystem;
    FGameplayMessageListenerHandle EquipmentListener;
    FGameplayMessageListenerHandle InventoryListener;
    FGameplayMessageListenerHandle ChargeListener;
    FDelegateHandle MaxPowerChangedHandle;

    UPROPERTY(Transient)
    TObjectPtr<const UTerItemActionDisplayData> ActionDisplayData;

    UPROPERTY(Transient)
    TMap<TObjectPtr<UTerItemInstance>, TObjectPtr<UTerItemEntryViewModel>> EntryCache;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UTerItemEntryViewModel>> EquipmentEntries;
};
