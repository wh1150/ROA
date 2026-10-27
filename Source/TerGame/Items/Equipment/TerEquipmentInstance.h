// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbilityTypes.h"
#include "GameplayAbilitySpecHandle.h"
#include "GameplayEffectTypes.h"
#include "Items/Equipment/TerEquipmentTypes.h"
#include "UObject/Object.h"
#include "TerEquipmentInstance.generated.h"

class UTerEquipmentManagerComponent;
class UTerItemDefinition;
class UTerItemInstance;
class ATerPresentationActor;
class UAbilitySystemComponent;
struct FTerResolvedEquipmentItem;
struct FTerEquipmentEffectSource;

/** Runtime state for equipment committed to an equipment manager slot. */
UCLASS(BlueprintType, NotBlueprintable)
class TERGAME_API UTerEquipmentInstance : public UObject
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintPure, Category="Ter|Equipment")
	FTerEquipmentSlot GetEquipmentSlot() const { return EquipmentSlotType; }

	UFUNCTION(BlueprintPure, Category="Ter|Equipment")
	UTerItemInstance* GetSourceItemInstance() const { return SourceItemInstance; }

	UFUNCTION(BlueprintPure, Category="Ter|Equipment")
	const UTerItemDefinition* GetSourceItemDefinition() const { return SourceItemDefinition; }

	TSubclassOf<ATerPresentationActor> GetResolvedPresentationActorClass() const { return ResolvedPresentationActorClass; }

	UFUNCTION(BlueprintPure, Category="Ter|Equipment")
	float GetAppliedPowerCost() const { return AppliedPowerCost; }

private:
	friend class UTerEquipmentManagerComponent;
	const FTerEquipmentEffectSource* GetEffectSource() const;
	static UTerEquipmentInstance* Create(
		UTerEquipmentManagerComponent* Outer,
		FTerEquipmentSlot EquipmentSlot,
		const UTerItemDefinition* SourceItemDefinition,
		const FTerResolvedEquipmentItem& Resolved,
		UTerItemInstance* SourceItemInstance);

	bool ApplyEffects(UAbilitySystemComponent* AbilitySystem, const TArray<FGameplayEffectSpecHandle>& Specs,
		const FTerEquipmentEffectSource& Source);
	void GrantPassiveAbilities();
	void StartEventSubscriptions();
	void RemoveEquipmentEffects();
	UPROPERTY(Transient) TObjectPtr<class UTerEquipmentEffectRuntime> EffectRuntime;

	/** Snapshot at commit; table edits do not silently alter the committed budget. */
	UPROPERTY(Transient)
	float AppliedPowerCost = 0.0f;

	/** The tag actually contributed to the ASC; removal must not consult the current slot layout. */
	UPROPERTY(Transient)
	FGameplayTag AppliedEquippedTag;

	UPROPERTY()
	FTerEquipmentSlot EquipmentSlotType = FTerEquipmentSlot();

	/** Always valid for committed equipment; owned by the player inventory. */
	UPROPERTY()
	TObjectPtr<UTerItemInstance> SourceItemInstance;

	/** Hard reference used after the request handle is released. */
	UPROPERTY()
	TObjectPtr<const UTerItemDefinition> SourceItemDefinition;

	/** Hard reference used to rebuild presentation independently of the completed request handle. */
	UPROPERTY()
	TSubclassOf<ATerPresentationActor> ResolvedPresentationActorClass;

	/** Keeps every resolved Equipped bundle asset resident for this equipment instance's lifetime. */
	UPROPERTY()
	TArray<TObjectPtr<UObject>> EquippedAssets;
};
