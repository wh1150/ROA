#pragma once

#include "AbilitySystemInterface.h"
#include "GameFramework/GameplayMessageSubsystem.h"
#include "Items/Equipment/TerEquipmentTypes.h"
#include "ModularPlayerState.h"
#include "Player/Combat/Data/TerPlayerSpec.h"
#include "TerPlayerState.generated.h"

class UAbilitySystemComponent;
class UTerAbilitySet;
class UTerPlayerAbilitySystemComponent;
class UTerPlayerAttributeSet;
class UTerPlayerAttributeDefaults;
class UTerBurstSlotUpgradeModuleData;
class UTerEquipmentManagerComponent;
class UTerInventoryManagerComponent;
class UTerQuickBarComponent;
class UTerItemDefinition;
class ATerPlayerState;
struct FOnAttributeChangeData;
struct FTerPlayerUIHealthRequest;

DECLARE_MULTICAST_DELEGATE_OneParam(FTerSaveSectionBundleReady, ATerPlayerState*);

/**
 * Ter PlayerState owning the player's Ability System Component.
 * Abilities granted here persist across respawns; the possessed character becomes the avatar.
 */
UCLASS()
class TERGAME_API ATerPlayerState : public AModularPlayerState, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	ATerPlayerState(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	//~IAbilitySystemInterface
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	//~End of IAbilitySystemInterface

	UFUNCTION(BlueprintPure, Category="Ter|AbilitySystem")
	UTerPlayerAbilitySystemComponent* GetTerAbilitySystemComponent() const { return AbilitySystemComponent; }

	UFUNCTION(BlueprintPure, Category="Ter|AbilitySystem")
	UTerPlayerAttributeSet* GetPlayerAttributes() const { return PlayerAttributes; }

	UFUNCTION(BlueprintPure, Category="Ter|Equipment")
	UTerEquipmentManagerComponent* GetEquipmentManagerComponent() const { return EquipmentManagerComponent; }

	UFUNCTION(BlueprintPure, Category="Ter|Inventory")
	UTerInventoryManagerComponent* GetInventoryManagerComponent() const { return InventoryManagerComponent; }

	UFUNCTION(BlueprintPure, Category="Ter|QuickBar")
	UTerQuickBarComponent* GetQuickBarComponent() const { return QuickBarComponent; }

	const FTerPlayerSpec& GetPlayerSpec() const { return Spec; }

	UFUNCTION(BlueprintPure, Category="Ter|Combat")
	UTerAttackMotionPreset* GetCurrentAttackPreset() const { return Spec.GetCurrentAttackPreset(); }

	UFUNCTION(BlueprintPure, Category="Ter|Combat")
	UTerAttackMotionData* GetAttackData(FGameplayTag AttackTag) const { return Spec.GetAttackData(AttackTag); }

	void SetAttackPresetForSlot(FTerEquipmentSlot EquipmentSlot, const UTerAttackMotionPreset* Preset);

	void ClearAttackPresetForSlot(FTerEquipmentSlot EquipmentSlot);

	void ResetCurrentAttackPreset();

	UFUNCTION(BlueprintCallable, Category="Ter|Combat|Burst Slot Upgrade Module")
	bool TryEquipBurstSlotUpgradeModule(
		UPARAM(meta=(Categories="Ter.Item.Equipment")) FGameplayTag AttackTag,
		UTerBurstSlotUpgradeModuleData* Module, FString& OutError);

	UFUNCTION(BlueprintPure, Category="Ter|Combat|Burst Slot Upgrade Module")
	UTerBurstSlotUpgradeModuleData* GetEquippedBurstSlotUpgradeModule(
		UPARAM(meta=(Categories="Ter.Item.Equipment")) FGameplayTag AttackTag) const;

	UFUNCTION(BlueprintCallable, Category="Ter|Combat|Burst Slot Upgrade Module")
	bool UnequipBurstSlotUpgradeModule(UPARAM(meta=(Categories="Ter.Item.Equipment")) FGameplayTag AttackTag);

	/** Grants AbilitySets on authority. Safe to call on every ASC init and possession; grants only once. */
	void GrantAbilitySets();

	bool IsSaveSectionBundleReady() const { return bSaveSectionBundleReady; }
	FTerSaveSectionBundleReady OnSaveSectionBundleReady;

	//~AActor interface
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	//~End of AActor interface

private:
    friend class FTerPlayerHealthViewModelTest;
	UPROPERTY(EditDefaultsOnly, Category="Ter|Combat")
	FTerPlayerSpec Spec;

	UPROPERTY(VisibleAnywhere, Category="Ter|AbilitySystem")
	TObjectPtr<UTerPlayerAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY(VisibleAnywhere, Category="Ter|AbilitySystem")
	TObjectPtr<UTerPlayerAttributeSet> PlayerAttributes;

	/** Applied once per PlayerState on authority, before AbilitySets and starting equipment. */
	UPROPERTY(EditDefaultsOnly, Category="Ter|AbilitySystem")
	TObjectPtr<UTerPlayerAttributeDefaults> AttributeDefaults;

	UPROPERTY(VisibleAnywhere, Category="Ter|Equipment")
	TObjectPtr<UTerEquipmentManagerComponent> EquipmentManagerComponent;

	UPROPERTY(VisibleAnywhere, Category="Ter|Inventory")
	TObjectPtr<UTerInventoryManagerComponent> InventoryManagerComponent;

	UPROPERTY(VisibleAnywhere, Category="Ter|QuickBar")
	TObjectPtr<UTerQuickBarComponent> QuickBarComponent;

	/** Always-granted player abilities. */
	UPROPERTY(EditDefaultsOnly, Category="Ter|AbilitySystem")
	TArray<TObjectPtr<UTerAbilitySet>> AbilitySets;

	/** Temporary starting loadout scaffold. Granted to Inventory and equipped through its ItemInstance. */
	UPROPERTY(EditDefaultsOnly, Category="Ter|Equipment")
	TObjectPtr<UTerItemDefinition> DefaultWeaponItemDefinition;

	/** Optional second starting item, using the same Inventory-to-Equipment path. */
	UPROPERTY(EditDefaultsOnly, Category="Ter|Equipment")
	TObjectPtr<UTerItemDefinition> AdditionalDefaultWeaponItemDefinition;

	/** Optional test potion, granted to Inventory and assigned to QuickBar slot 1 (index 0) at BeginPlay. */
	UPROPERTY(EditDefaultsOnly, Category="Ter|Inventory")
	TObjectPtr<UTerItemDefinition> DefaultRechargeableItemDefinition;

	bool bAbilitySetsGranted = false;
	bool bSaveSectionBundleReady = false;

	void UpdateSaveSectionBundleReady();

    // --- GAS 변경만 라우터로 전달한다. HUD 및 ViewModel을 직접 참조하지 않는다.
    void StartHealthMessages();
    void StopHealthMessages();
    void BroadcastHealth();
    void HandleHealthChanged(const FOnAttributeChangeData& Data);
    void HandleHealthRequest(FGameplayTag Channel, const FTerPlayerUIHealthRequest& Message);

    FDelegateHandle HealthChangedHandle;
    FDelegateHandle MaxHealthChangedHandle;
    FDelegateHandle RegenerativeArmorChangedHandle;
    FDelegateHandle MaxRegenerativeArmorChangedHandle;
    FGameplayMessageListenerHandle HealthRequestHandle;
};
