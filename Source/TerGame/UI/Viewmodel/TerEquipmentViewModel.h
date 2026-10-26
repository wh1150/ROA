#pragma once

#include "GameFramework/GameplayMessageSubsystem.h"
#include "MVVMViewModelBase.h"
#include "Items/Equipment/TerEquipmentTypes.h"
#include "Items/Equipment/TerEquipmentSetTypes.h"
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

    /** Hook for UI OnCandidateItemSelected. True means accepted, not async load completion. */
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Equipment|Action")
    bool Equip(FTerEquipmentSlot Slot, UTerItemInstance* ItemInstance);

    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Equipment|Action")
    bool Unequip(FTerEquipmentSlot Slot);

    UFUNCTION(BlueprintPure, FieldNotify, Category="Equipment")
    TArray<UObject*> GetSlotListItems() const;

    UFUNCTION(BlueprintPure, FieldNotify, Category="Equipment")
    TArray<UObject*> GetCandidateListItems() const;

    // --- 전신샷은 전체 보유 아이템, 부위 선택은 장착 후보의 원본 인스턴스를 제공한다.
    UFUNCTION(BlueprintPure, FieldNotify, Category="Equipment|Selection")
    TArray<UObject*> GetInventoryListItems() const;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Equipment")
    TArray<TObjectPtr<UTerEquipmentSlotViewModel>> Slots;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Equipment|Selection")
    bool bHasSelectedSlot = false;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Equipment|Selection")
    FTerEquipmentSlot SelectedSlot;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Equipment|Selection")
    TObjectPtr<UTerItemEntryViewModel> SelectedEquippedItem;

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
    ATerPlayerState* GetSourcePlayerState() const;
    void RefreshSelection();
    void RefreshInventoryListItems();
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
