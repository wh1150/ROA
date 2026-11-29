// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "GameplayEffectTypes.h"
#include "GameplayAbilitySpecHandle.h"
#include "Items/Equipment/TerEquipmentTypes.h"
#include "Items/Equipment/TerEquipmentEffectSource.h"
#include "Items/TerItemActionTypes.h"
#include "Items/TerItemMessages.h"
#include "Save/TerSaveSectionParticipant.h"
#include "Combat/TerBurstModifierProvider.h"
#include "TerEquipmentManagerComponent.generated.h"

class APawn;
class UTerEquipmentInstance;
class UTerItemDefinition;
class UTerItemFragment_BurstSlotUpgradeModule;
class UTerItemInstance;
struct FStreamableHandle;

/** Temporary loaded-item interpretation; committed UObject owners retain the referenced assets. */
struct FTerResolvedEquipmentItem
{
	TSubclassOf<class ATerPresentationActor> PresentationActorClass;
	const class UTerAttackMotionPreset* AttackMotionPreset = nullptr;
	const class UTerGuardMotionData* GuardMotionData = nullptr;
	float PowerCost = 0.0f;
	bool bHasEffects = false;
	FTerEquipmentEffectSource EffectSource;
	TArray<TObjectPtr<UObject>> EquippedAssets;
};

USTRUCT()
struct TERGAME_API FTerEquipmentSaveEntry
{
	GENERATED_BODY()

	UPROPERTY()
	FString SlotType;

	UPROPERTY()
	int32 SlotIndex = INDEX_NONE;

	UPROPERTY()
	FString InstanceId;
};

USTRUCT()
struct TERGAME_API FTerEquipmentSaveData
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FTerEquipmentSaveEntry> Entries;
};

USTRUCT()
struct FTerEquipmentSetRuntimeRecord
{
	GENERATED_BODY()
	
	UPROPERTY()
	TObjectPtr<class UTerEquipmentSetDefinition> Definition;
	
	UPROPERTY()
	int32 StageIndex = INDEX_NONE;
	
	UPROPERTY()
	TObjectPtr<class UTerEquipmentEffectRuntime> Runtime;
};

class UTerEquipmentActorRegistry;
class UTerBurstSlotUpgradeModuleData;

DECLARE_MULTICAST_DELEGATE(FTerEquipmentActorsChanged);

/** PlayerState-owned equipment state and application entry point. */
UCLASS(ClassGroup=(Ter), meta=(BlueprintSpawnableComponent))
class TERGAME_API UTerEquipmentManagerComponent : public UActorComponent, public ITerSaveSectionParticipant, public ITerBurstModifierProvider
{
	GENERATED_BODY()

public:
	UTerEquipmentManagerComponent();
	virtual FTerBurstModifiers GetBurstModifiers(int32 BurstNumber) const override;
	UFUNCTION(BlueprintPure, Category="Ter|Equipment")
	TArray<FTerEquipmentSetSummary> GetEquipmentSets() const { return SetSummaries; }

	void RegisterEffectRuntime(class UTerEquipmentEffectRuntime* Runtime);
	void UnregisterEffectRuntime(class UTerEquipmentEffectRuntime* Runtime);
	int32 CountOwnedEffectStacks(class UAbilitySystemComponent* Target, FActiveGameplayEffectHandle Handle) const;


	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Equipment")
	TArray<FTerEquipmentSlotLayout> SlotLayout;

	/** Raw layout labels for ItemInstance/Fragment presentation queries. */
	UFUNCTION(BlueprintPure, Category="Ter|Equipment")
	FTerItemInfoContext GetItemInfoContext() const;

	/** Shared by item info and the future Equipment VM; missing names warn and use tag text. */
	UFUNCTION(BlueprintCallable, Category="Ter|Equipment")
	FText GetSlotDisplayName(FGameplayTag SlotType) const;

	UFUNCTION(BlueprintPure, Category="Ter|Equipment")
	bool IsValidSlot(FTerEquipmentSlot EquipmentSlot) const;

	/** True when the layout marks this slot type swap only (an equipped item can be replaced, never just removed). */
	UFUNCTION(BlueprintPure, Category="Ter|Equipment")
	bool IsSwapOnlySlot(FGameplayTag SlotType) const;

	UFUNCTION(BlueprintPure, Category="Ter|Equipment")
	FGameplayTag GetEquippedTagForSlot(FTerEquipmentSlot EquipmentSlot) const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

	/** Loads and equips an ItemInstance owned by this player's InventoryManager. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|Equipment")
	bool EquipItem(UTerItemInstance* ItemInstance, FTerEquipmentSlot EquipmentSlot);

	/** Clears this item's committed slot or pending equip, also canceling the same item's pending moves to other cells. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|Equipment")
	bool UnequipItem(UTerItemInstance* ItemInstance, FTerEquipmentSlot EquipmentSlot);

	/** Inventory removal cancels all requests and clears the actual source slot. */
	bool RemoveItemEquipment(UTerItemInstance* ItemInstance);

	/** Clears only the specified cell; public requests must pass current layout validation. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|Equipment")
	bool ClearEquipment(FTerEquipmentSlot EquipmentSlot);

	UFUNCTION(BlueprintPure, Category="Ter|Equipment")
	const UTerItemDefinition* GetItemDefinition(FTerEquipmentSlot EquipmentSlot) const;

	UFUNCTION(BlueprintPure, Category="Ter|Equipment")
	const UTerEquipmentInstance* GetEquipmentInstance(FTerEquipmentSlot EquipmentSlot) const;

	UFUNCTION(BlueprintPure, Category="Ter|Equipment")
	const UTerItemInstance* GetEquippedItem(FTerEquipmentSlot EquipmentSlot) const;

	/** Sum of the costs recorded by committed equipment; pending requests do not consume power. */
	UFUNCTION(BlueprintPure, Category="Ter|Equipment")
	float GetUsedPower() const;

	/** Reapplies all loaded equipment definitions to the current pawn's presentation component. */
	UFUNCTION(BlueprintCallable, Category="Ter|Equipment")
	void RefreshEquipmentPresentation();

	/** Reapplies avatar-side equipment and activates existing passives without granting new specs. */
	void InitializeEquipmentForAvatar(APawn* Avatar);

	/** Removes owned item/set runtimes, invokes player-effect cleanup, then reapplies loaded equipment.
	 * Does not change equipped items, slots, budget, or module ability grants. */
	bool RestoreEquipmentForRecovery(TFunctionRef<void()> RemoveTemporaryPlayerEffects);

	/** 장비가 요청하는 액터 태그(Ter.Item.Equipment.Actor.*)와 스폰할 액터 클래스입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Equipment")
	TObjectPtr<UTerEquipmentActorRegistry> EquipmentActorRegistry;

	/** 확정 장착된 Burst Slot Upgrade Module을 공용 칸 인덱스 순서로 반환합니다. */
	UFUNCTION(BlueprintPure, Category="Ter|Equipment")
	void GetBurstSlotUpgradeModules(TArray<UTerBurstSlotUpgradeModuleData*>& OutModules) const;

	/** Every equipment actor tag currently requested by equipped Burst Slot Upgrade Modules. */
	UFUNCTION(BlueprintPure, Category="Ter|Equipment")
	FGameplayTagContainer GetRequiredEquipmentActors() const;

	/** Call after anything that requests equipment actors changes; the pawn's EquipmentActorComponent resyncs. */
	void NotifyEquipmentActorsChanged() { OnEquipmentActorsChanged.Broadcast(); }
	FTerEquipmentActorsChanged OnEquipmentActorsChanged;

private:
	struct FMutationScope
	{
		UTerEquipmentManagerComponent& Manager;

		explicit FMutationScope(UTerEquipmentManagerComponent& InManager) : Manager(InManager)
		{
			++Manager.MutationDepth;
		}

		~FMutationScope()
		{
			--Manager.MutationDepth;
			Manager.FlushEquipmentChanges();
		}
	};

	void FlushEquipmentChanges();
	void RecalculateSets();
	void ClearSetEffects();
	bool ValidateSetDefinitions(const TArray<const UTerItemDefinition*>& Definitions, FString& Error) const;
	
	UPROPERTY(Transient)
	TArray<TObjectPtr<class UTerEquipmentEffectRuntime>> EffectRuntimes;
	
	UPROPERTY(Transient)
	TArray<FTerEquipmentSetRuntimeRecord> SetRuntimes;
	
	UPROPERTY(Transient)
	TArray<FTerEquipmentSetSummary> SetSummaries;
	
	UPROPERTY(Transient)
	TArray<FTerEquipmentChangedMessage> QueuedChanges;
	
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTerEquipmentInstance>> PendingPassiveGrants;
	
	int32 MutationDepth = 0;
	uint32 EquipmentRevision = 0;
	bool bSetsDirty = false;
	bool bFlushingChanges = false;
	bool bEndingEquipment = false;
	bool bRestoringEquipment = false;
	
	friend class UTerEquipmentInstance;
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

	struct FPreparedEquipmentEntry
	{
		FTerEquipmentSlot EquipmentSlot = FTerEquipmentSlot();
		FGuid ItemInstanceId;
		TObjectPtr<const UTerItemDefinition> ItemDefinition;
	};

	bool BeginApplyItem(const UTerItemDefinition* ItemDefinition, UTerItemInstance* ItemInstance, FTerEquipmentSlot EquipmentSlot);
	void HandleItemDefinitionLoaded(TSharedPtr<FStreamableHandle> LoadHandle, FTerEquipmentSlot EquipmentSlot, uint32 LoadRevision);
	void HandleItemDefinitionLoadCanceled(TSharedPtr<FStreamableHandle> LoadHandle, FTerEquipmentSlot EquipmentSlot, uint32 LoadRevision);
	bool CommitLoadedItemDefinition(FTerEquipmentSlot EquipmentSlot, const UTerItemDefinition* ItemDefinition, UTerItemInstance* ItemInstance, bool bValidateLoadout = true);
	bool ValidateEquipmentDuplicates(const UTerItemInstance* ItemInstance, FTerEquipmentSlot EquipmentSlot) const;
	bool ValidateEquipmentPower(const UTerItemInstance* ItemInstance, FTerEquipmentSlot EquipmentSlot, float NewPowerCost) const;
	bool RemoveCommittedEquipment(FTerEquipmentSlot EquipmentSlot, bool bBroadcastChange = true);
	void RemoveModuleAbility(FTerEquipmentSlot EquipmentSlot);
	void BroadcastEquipmentChange(FTerEquipmentSlot Slot, UTerItemInstance* PreviousItem, UTerItemInstance* CurrentItem);
	/** Clears an existing cell on authority even when the authored layout has become invalid. */
	bool ClearEquipmentInternal(FTerEquipmentSlot EquipmentSlot);
	bool ApplyEquipmentPresentation(FTerEquipmentSlot EquipmentSlot, const UTerEquipmentInstance* EquipmentInstance);
	void CancelEquipmentLoad(FTerEquipmentSlot EquipmentSlot);
	void ReleaseCompletedEquipmentLoad(FTerEquipmentSlot EquipmentSlot);
	void SetEquipmentSlotTag(UTerEquipmentInstance* EquipmentInstance, bool bEquipped);
	bool ResolveLoadedEquipmentItem(FTerEquipmentSlot EquipmentSlot, const UTerItemDefinition* ItemDefinition,
		FTerResolvedEquipmentItem& OutResolved, FString& OutError) const;
	bool ResolveEquippedItemForSaveLoad(FTerEquipmentSlot EquipmentSlot, const UTerItemDefinition* ItemDefinition, FString& OutError) const;
	void ResetEquipmentForSaveLoad();
	void CollectSlotLayoutErrors(TArray<FString>& Errors) const;
	bool ValidateSlotLayout(FString& OutError) const;
	bool GetCachedSlotLayoutValidity(FString& OutError) const;
	mutable bool bSlotLayoutValidated = false;
	mutable bool bSlotLayoutValid = false;
	mutable FString SlotLayoutError;
	void CancelPendingItem(UTerItemInstance* ItemInstance);

	class UTerWeaponPresentationComponent* GetCurrentWeaponPresentationComponent() const;

	/** PlayerState-owned equipment committed after its Equipped bundle is ready. */
	UPROPERTY(Transient)
	TMap<FTerEquipmentSlot, TObjectPtr<UTerEquipmentInstance>> EquipmentInstances;

	/** Pending replacements retain the current equipment until their bundle finishes loading successfully. */
	UPROPERTY(Transient)
	TMap<FTerEquipmentSlot, TObjectPtr<const UTerItemDefinition>> PendingItemDefinitions;

	/** Every pending request retains its inventory source. */
	UPROPERTY(Transient)
	TMap<FTerEquipmentSlot, TObjectPtr<UTerItemInstance>> PendingItemInstances;

	TMap<FTerEquipmentSlot, uint32> EquipmentLoadRevisions;
	TMap<FTerEquipmentSlot, FGameplayAbilitySpecHandle> ModuleAbilityHandles;
	TMap<FTerEquipmentSlot, TSharedPtr<FStreamableHandle>> EquipmentLoadHandles;

	mutable TArray<FPreparedEquipmentEntry> PreparedEquipmentEntries;
	bool bHasPreparedSaveData = false;
};
