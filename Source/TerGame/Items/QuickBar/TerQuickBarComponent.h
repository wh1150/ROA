#pragma once

#include "Components/ActorComponent.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Player/Component/TerInventoryManagerComponent.h"
#include "Save/TerSaveSectionParticipant.h"
#include "TerQuickBarTypes.h"
#include "TerQuickBarComponent.generated.h"

class APlayerController;
class UTerItemDefinition;
class UTerItemInstance;
struct FTerItemChargeChangedMessage;

USTRUCT()
struct TERGAME_API FTerQuickBarSaveSlot
{
	GENERATED_BODY()

	UPROPERTY()
	FString PrimaryAssetId;

	UPROPERTY()
	FString InstanceId;
};

USTRUCT()
struct TERGAME_API FTerQuickBarSaveData
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FTerQuickBarSaveSlot> Slots;
};

USTRUCT()
struct TERGAME_API FTerQuickBarRuntimeSlot
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<const UTerItemDefinition> Definition;

	UPROPERTY()
	TWeakObjectPtr<UTerItemInstance> ItemInstance;
};

/** PlayerState-owned two-slot consumable quick bar. */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerQuickBarComponent : public UActorComponent, public ITerSaveSectionParticipant
{
	GENERATED_BODY()

public:
	static constexpr int32 NumSlots = 2;

	/** Assigns an Inventory-owned consumable stack. The same Definition is moved from any other slot. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="QuickBar")
	bool AssignItemToSlot(int32 SlotIndex, UTerItemInstance* ItemInstance);

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="QuickBar")
	bool ClearSlot(int32 SlotIndex);

	/** Sends the shared item-use event for an active slot. */
	bool UseSlot(int32 SlotIndex, APlayerController* Instigator);

	UFUNCTION(BlueprintPure, Category="QuickBar")
	FTerQuickBarChangedMessage GetSlotState(int32 SlotIndex) const;

private:
	struct FPreparedQuickBarSlot
	{
		TObjectPtr<const UTerItemDefinition> Definition;
		FGuid InstanceId;
	};

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual FName GetSaveCategory() const override;
	virtual FName GetSaveSectionName() const override;
	virtual int32 GetSaveSectionVersion() const override;
	virtual int32 GetSaveLoadPriority() const override;
	virtual bool CaptureSaveData(FString& OutDataJson, FString& OutError) const override;
	virtual bool CollectSaveAssets(const FString& DataJson, bool bResetToDefault,
		const FTerSaveAssetCollectionContext& Context, FTerSaveAssetRequests& OutRequests, FString& OutError) const override;
	virtual bool PrepareSaveData(const FString& DataJson, bool bResetToDefault, FString& OutError) override;
	virtual bool ValidatePreparedSaveData(FString& OutError) const override;
	virtual void ApplyPreparedSaveData() override;
	virtual void DiscardPreparedSaveData() override;

	UFUNCTION()
	void HandleInventoryChanged(ETerInventoryChangeType ChangeType, UTerItemInstance* ItemInstance, int32 InventoryIndex);
	void HandleItemChargeChanged(FGameplayTag Channel, const FTerItemChargeChangedMessage& Message);
	void HandleStateRequest(FGameplayTag Channel, const FTerQuickBarStateRequest& Request);

	bool CanMutateQuickBar() const;
	bool IsValidSlotIndex(int32 SlotIndex) const;
	UTerInventoryManagerComponent* GetInventoryManager() const;
	UTerItemInstance* FindFallbackInstance(const UTerItemDefinition* Definition) const;
	void ResolveSlotInstance(int32 SlotIndex);
	void BroadcastSlotChanged(int32 SlotIndex) const;

	UPROPERTY(Transient)
	TArray<FTerQuickBarRuntimeSlot> Slots;
	TArray<FPreparedQuickBarSlot> PreparedSlots;
	bool bHasPreparedSaveData = false;
	FGameplayMessageListenerHandle ChargeChangedListener;
	FGameplayMessageListenerHandle StateRequestListener;
};
