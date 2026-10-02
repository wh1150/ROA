#pragma once

#include "AbilitySystemInterface.h"
#include "Items/Equipment/TerEquipmentTypes.h"
#include "ModularPlayerState.h"
#include "Player/Combat/Data/TerPlayerSpec.h"
#include "TerPlayerState.generated.h"

class UAbilitySystemComponent;
class UTerAbilitySet;
class UTerAbilitySystemComponent;
class UTerEquipmentManagerComponent;
class UTerEquipmentDefinition;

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
	UTerAbilitySystemComponent* GetTerAbilitySystemComponent() const { return AbilitySystemComponent; }

	UFUNCTION(BlueprintPure, Category="Ter|Equipment")
	UTerEquipmentManagerComponent* GetEquipmentManagerComponent() const { return EquipmentManagerComponent; }

	const FTerPlayerSpec& GetPlayerSpec() const { return Spec; }

	UFUNCTION(BlueprintPure, Category="Ter|Combat")
	UTerAttackMotionPreset* GetCurrentAttackPreset() const { return Spec.GetCurrentAttackPreset(); }

	UFUNCTION(BlueprintPure, Category="Ter|Combat")
	UTerAttackMotionData* GetAttackData(ETerAttackType AttackType) const { return Spec.GetAttackData(AttackType); }

	UFUNCTION(BlueprintCallable, Category="Ter|Combat")
	void SetCurrentAttackPreset(const UTerAttackMotionPreset* Preset);

	UFUNCTION(BlueprintCallable, Category="Ter|Combat")
	void ResetCurrentAttackPreset();

	/** Grants AbilitySets on authority. Safe to call on every ASC init and possession; grants only once. */
	void GrantAbilitySets();

	//~AActor interface
	virtual void PostInitializeComponents() override;
	//~End of AActor interface

private:
	UPROPERTY(EditDefaultsOnly, Category="Ter|Combat")
	FTerPlayerSpec Spec;

	UPROPERTY(VisibleAnywhere, Category="Ter|AbilitySystem")
	TObjectPtr<UTerAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY(VisibleAnywhere, Category="Ter|Equipment")
	TObjectPtr<UTerEquipmentManagerComponent> EquipmentManagerComponent;

	/** Always-granted player abilities. */
	UPROPERTY(EditDefaultsOnly, Category="Ter|AbilitySystem")
	TArray<TObjectPtr<UTerAbilitySet>> AbilitySets;

	/** Temporary debug-only gameplay entry scaffold. Replace with inventory/UI equipment selection. */
	UPROPERTY(EditDefaultsOnly, Category="Ter|Equipment")
	TObjectPtr<UTerEquipmentDefinition> DefaultWeaponDefinition;

	/** Slot used exclusively by DefaultWeaponDefinition while the debug scaffold exists. */
	UPROPERTY(EditDefaultsOnly, Category="Ter|Equipment")
	ETerEquipmentSlot DefaultWeaponSlot = ETerEquipmentSlot::Weapon1;

	bool bAbilitySetsGranted = false;
};
