// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Items/Equipment/TerEquipmentEffectSource.h"
#include "Engine/DataTable.h"
#include "Items/TerItemFragment.h"
#include "UObject/SoftObjectPtr.h"
#include "TerItemFragment_EquipmentEffects.generated.h"

class UAbilitySystemComponent;
class UDataTable;
class UTerGameplayAbility_EquipmentPassive;
class UGameplayEffect;
struct FTerEquipmentRow;
class UTerEquipmentEffectRegistry;
struct FTerEquipmentEffectRow;

/** Static equipment effects. Committed EquipmentInstances own all granted handles. */
UCLASS()
class TERGAME_API UTerItemFragment_EquipmentEffects : public UTerItemFragment
{
	GENERATED_BODY()

public:
	FTerEquipmentEffectSource GetEffectSource(const UTerItemDefinition& Definition) const;
	bool ValidateSetMembership(FString& OutError) const;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Equipment|Set", meta=(Categories="Ter.Item.Set"))
	FGameplayTag SetTag;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Equipment|Set")
	TObjectPtr<class UTerEquipmentSetDefinition> SetDefinition;

	virtual void GetInfoRows(const UTerItemInstance& Instance, TArray<FTerItemInfoRow>& OutRows, const FTerItemInfoContext& Context = FTerItemInfoContext()) const override;

	/** Uses the owning ItemDefinition's common RowName. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Equipment|Data", meta=(RequiredAssetDataTags="RowStructure=/Script/TerGame.TerEquipmentRow"))
	TObjectPtr<UDataTable> EquipmentTable;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Equipment|Effects")
	TObjectPtr<UTerEquipmentEffectRegistry> EffectRegistry;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Equipment|Effects")
	TArray<FTerEquipmentEffectEntry> Effects;

	/** Granted at level 1; the passive activates itself on grant/avatar assignment and is removed on unequip. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Equipment|Effects", meta=(AssetBundles="Equipped"))
	TArray<TSoftClassPtr<UTerGameplayAbility_EquipmentPassive>> PassiveAbilities;

	const FTerEquipmentRow* GetEquipmentData(const UTerItemDefinition& Definition, FString& OutError) const;
	bool ValidateLoadedEffects(const UTerItemDefinition& Definition, FString& OutError) const;
	const FTerEquipmentEffectRow* ResolveEffectRow(const FTerEquipmentEffectEntry& Entry, const UTerItemDefinition& Definition, FString& OutError) const;
	bool BuildEffectSpecs(UAbilitySystemComponent& AbilitySystem, const UTerItemDefinition& Definition,
		UObject* SourceObject, TArray<FGameplayEffectSpecHandle>& OutSpecs, FString& OutError) const;
	bool BuildEventEffectSpec(const FTerEquipmentEffectEntry& Entry, UAbilitySystemComponent& SourceASC,
		UAbilitySystemComponent& TargetASC, const UTerItemDefinition& Definition, UObject* SourceObject,
		FGameplayEffectSpecHandle& OutSpec, FString& OutError) const;

#if WITH_EDITOR
	virtual EDataValidationResult ValidateFragment(const UTerItemDefinition& OwnerDefinition, FDataValidationContext& Context) const override;
#endif
};
