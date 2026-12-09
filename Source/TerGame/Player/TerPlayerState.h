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
class UTerEquipmentManagerComponent;
class UTerInventoryManagerComponent;
class UTerQuickBarComponent;
class UTerObjectiveTrackerComponent;
class UTerSkillComponent;
class UTerCurrencyComponent;
class UTerFeatureAccessComponent;
class UTerItemDefinition;
class ATerPlayerState;
struct FOnAttributeChangeData;
struct FTerPlayerUIHealthRequest;
struct FTerPlayerUIDashRequest;

DECLARE_MULTICAST_DELEGATE_OneParam(FTerSaveSectionBundleReady, ATerPlayerState*);
DECLARE_MULTICAST_DELEGATE(FTerPlayerStateRestored);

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

	UFUNCTION(BlueprintPure, Category="Ter|Skills")
	UTerSkillComponent* GetSkillComponent() const { return SkillComponent; }

	UFUNCTION(BlueprintPure, Category="Ter|Currency")
	UTerCurrencyComponent* GetCurrencyComponent() const { return CurrencyComponent; }

	/** 스킬 등으로 얻은 포션 최대 사용 횟수 보너스다. 충전 아이템의 최대 횟수에 더한다. */
	UFUNCTION(BlueprintPure, Category="Ter|Inventory")
	int32 GetPotionMaxChargesBonus() const;

	/** 스킬 등으로 얻은 포션 회복량 보너스다. 충전 아이템의 회복량에 더한다. */
	UFUNCTION(BlueprintPure, Category="Ter|Inventory")
	float GetPotionHealBonus() const;

	const FTerPlayerSpec& GetPlayerSpec() const { return Spec; }

	UFUNCTION(BlueprintPure, Category="Ter|Combat")
	UTerAttackMotionPreset* GetCurrentAttackPreset() const { return Spec.GetCurrentAttackPreset(); }

	UFUNCTION(BlueprintPure, Category="Ter|Combat")
	UTerAttackMotionData* GetAttackData(FGameplayTag AttackTag) const { return Spec.GetAttackData(AttackTag); }

	void SetAttackPresetForSlot(FTerEquipmentSlot EquipmentSlot, const UTerAttackMotionPreset* Preset);

	void ClearAttackPresetForSlot(FTerEquipmentSlot EquipmentSlot);

	void ResetCurrentAttackPreset();

	/** Grants AbilitySets on authority. Safe to call on every ASC init and possession; grants only once. */
	void GrantAbilitySets();

	/** Refills resource bases to their current maxima on authority. */
	bool SettleAbilitySystem();

	/** Authority-only recovery after avatar initialization. Does not revive a dead avatar.
	 * Equipment failure still refills resources/charges and returns false; unavailable/dead avatars reject.
	 * Interrupted equipment recovery attempts reapplication, without transactional rollback. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Ter|Recovery")
	bool RestoreForRestOrRespawn();

	bool IsSaveSectionBundleReady() const { return bSaveSectionBundleReady; }
	FTerSaveSectionBundleReady OnSaveSectionBundleReady;

	/** 서버에서 저장 데이터 전체 적용이 끝난 뒤 호출한다. 각 시스템은 복원된 값으로 회복·쿨타임 등을 재확인한다.
	 * 캐릭터 생성 완료 알림은 아니므로, 캐릭터 컴포넌트는 ASC 초기화 때도 현재 상태를 확인해야 한다. */
	FTerPlayerStateRestored OnPlayerStateRestored;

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

	UPROPERTY(VisibleAnywhere, Category="Ter|Objectives")
	TObjectPtr<UTerObjectiveTrackerComponent> ObjectiveTrackerComponent;

	UPROPERTY(VisibleAnywhere, Category="Ter|Skills")
	TObjectPtr<UTerSkillComponent> SkillComponent;

	UPROPERTY(VisibleAnywhere, Category="Ter|Currency")
	TObjectPtr<UTerCurrencyComponent> CurrencyComponent;

	UPROPERTY(VisibleAnywhere, Category="Ter|Player")
	TObjectPtr<UTerFeatureAccessComponent> FeatureAccessComponent;

	/** Always-granted player abilities. */
	UPROPERTY(EditDefaultsOnly, Category="Ter|AbilitySystem")
	TArray<TObjectPtr<UTerAbilitySet>> AbilitySets;

	/** Temporary starting loadout scaffold. Granted to Inventory and equipped through its ItemInstance. */
	UPROPERTY(EditDefaultsOnly, Category="Ter|Equipment")
	TObjectPtr<UTerItemDefinition> DefaultWeaponItemDefinition;

	/** Optional second starting item, using the same Inventory-to-Equipment path. */
	UPROPERTY(EditDefaultsOnly, Category="Ter|Equipment")
	TObjectPtr<UTerItemDefinition> AdditionalDefaultWeaponItemDefinition;

	/** Starting appearance items (2026-11-25): granted and always equipped through the same Inventory-to-Equipment path. */
	UPROPERTY(EditDefaultsOnly, Category="Ter|Equipment")
	TArray<TObjectPtr<UTerItemDefinition>> DefaultAppearanceItemDefinitions;

	/** Starting appearance items that are only owned, not equipped (2026-11-25: Wing2, Tail1 to pick in the appearance screen). */
	UPROPERTY(EditDefaultsOnly, Category="Ter|Equipment")
	TArray<TObjectPtr<UTerItemDefinition>> DefaultAppearanceOwnedItemDefinitions;

	/** Grant both starting weapons even when automatic equip is disabled. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Ter|Equipment", meta=(AllowPrivateAccess="true"))
	bool bAutoEquipDefaultWeapons = true;

	/** Optional test potion, granted to Inventory and assigned to QuickBar slot 1 (index 0) at BeginPlay. */
	UPROPERTY(EditDefaultsOnly, Category="Ter|Inventory")
	TObjectPtr<UTerItemDefinition> DefaultRechargeableItemDefinition;

	bool bAbilitySetsGranted = false;
	bool bRestoringForRestOrRespawn = false;
	bool bSaveSectionBundleReady = false;

	void UpdateSaveSectionBundleReady();
	void HandleSaveSectionsApplied();
	FDelegateHandle SaveSectionsAppliedHandle;

	/** 포션 최대 횟수 보너스가 바뀌면 인벤토리의 충전 아이템 현재 횟수를 맞춘다. */
	void HandlePotionMaxChargesBonusChanged(const FOnAttributeChangeData& Data);
	FDelegateHandle PotionMaxChargesBonusChangedHandle;

    // --- GAS 변경만 라우터로 전달한다. HUD 및 ViewModel을 직접 참조하지 않는다.
    void StartHealthMessages();
    void StopHealthMessages();
    void BroadcastHealth();
    void HandleHealthChanged(const FOnAttributeChangeData& Data);
    void HandleHealthRequest(FGameplayTag Channel, const FTerPlayerUIHealthRequest& Message);
    void BroadcastDashCharges(bool bForce = false);
    void HandleDashMaximumChanged(const FOnAttributeChangeData& Data);
    void HandleDashRequest(FGameplayTag Channel, const FTerPlayerUIDashRequest& Message);
    void HandleDashTagsChanged(FGameplayTag Tag, int32 Count);
    void FlushDashState();

    FDelegateHandle HealthChangedHandle;
    FDelegateHandle MaxHealthChangedHandle;
    FDelegateHandle RegenerativeArmorChangedHandle;
    FDelegateHandle MaxRegenerativeArmorChangedHandle;
    FGameplayMessageListenerHandle HealthRequestHandle;
    FGameplayMessageListenerHandle DashRequestHandle;
    FDelegateHandle DashMaximumChangedHandle;
    FDelegateHandle DashTagsChangedHandle;
    FTimerHandle DashRefreshTimer;
};
