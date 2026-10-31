#pragma once

#include "GameFramework/GameplayMessageSubsystem.h"
#include "GameplayTagContainer.h"
#include "MVVMViewModelBase.h"
#include "TerInventoryViewModel.generated.h"

class APlayerController;
class ATerPlayerState;
class UTerItemInstance;
class UTerItemEntryViewModel;
class UTerItemActionDisplayData;
struct FTerInventoryChangedMessage;
struct FTerEquipmentChangedMessage;
struct FTerItemChargeChangedMessage;

UCLASS(BlueprintType, Blueprintable)
class TERGAME_API UTerInventoryViewModel : public UMVVMViewModelBase
{
    GENERATED_BODY()

public:
    UTerInventoryViewModel();

    UFUNCTION(BlueprintCallable, Category="Inventory|Source")
    bool StartListening(APlayerController* PlayerController);

    UFUNCTION(BlueprintCallable, Category="Inventory|Source")
    void StopListening();

    UFUNCTION(BlueprintCallable, Category="Inventory")
    void Refresh();

    UFUNCTION(BlueprintCallable, Category="Inventory|Configuration")
    void SetDisplayCategories(const FGameplayTagContainer& Categories);

    UFUNCTION(BlueprintCallable, Category="Inventory|Configuration")
    void SetActionDisplayData(const UTerItemActionDisplayData* DisplayData);

    UFUNCTION(BlueprintCallable, Category="Inventory|Configuration")
    void SetShopContext(bool bShop);

    /** Directly usable as ListView SetListItems input. */
    UFUNCTION(BlueprintPure, FieldNotify, Category="Inventory")
    TArray<UObject*> GetListItems() const;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Inventory")
    TArray<TObjectPtr<UTerItemEntryViewModel>> Entries;

    /** Parent tags include child categories. Empty means no categories displayed. Equipment is always excluded. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Inventory|Configuration", meta=(Categories="Ter.Item.Category"))
    FGameplayTagContainer DisplayCategories;

    UPROPERTY(BlueprintReadOnly, FieldNotify, Category="Inventory")
    bool bIsShop = false;

protected:
    virtual void BeginDestroy() override;

private:
    void RefreshOnce();
    void RefreshItem(UTerItemInstance* Item);
    bool bRefreshing = false;
    bool bRefreshPending = false;
    ATerPlayerState* GetSourcePlayerState() const;
    void HandleInventoryChanged(FGameplayTag Channel, const FTerInventoryChangedMessage& Message);
    void HandleEquipmentChanged(FGameplayTag Channel, const FTerEquipmentChangedMessage& Message);
    void HandleChargeChanged(FGameplayTag Channel, const FTerItemChargeChangedMessage& Message);

    TWeakObjectPtr<APlayerController> OwnerController;
    TWeakObjectPtr<ATerPlayerState> SourcePlayerState;
    FGameplayMessageListenerHandle InventoryListener;
    FGameplayMessageListenerHandle EquipmentListener;
    FGameplayMessageListenerHandle ChargeListener;

    UPROPERTY(Transient)
    TObjectPtr<const UTerItemActionDisplayData> ActionDisplayData;

    /** Retain per-instance identity even while a category is hidden. Removed items are evicted. */
    UPROPERTY(Transient)
    TMap<TObjectPtr<UTerItemInstance>, TObjectPtr<UTerItemEntryViewModel>> EntryCache;
};
