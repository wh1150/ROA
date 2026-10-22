// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "GameplayEffectTypes.h"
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

UENUM(BlueprintType)
enum class ETerEquipmentEffectTiming : uint8
{
	Persistent,
	TagConditional,
	EventDuration,
	EventInstant,
	EventStack
};

UENUM(BlueprintType)
enum class ETerEquipmentEffectTarget : uint8
{
	Self,
	EventTarget
};

USTRUCT(BlueprintType)
struct TERGAME_API FTerEquipmentEffectEntry
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect")
	ETerEquipmentEffectTiming Timing = ETerEquipmentEffectTiming::Persistent;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect")
	ETerEquipmentEffectTarget Target = ETerEquipmentEffectTarget::Self;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect")
	FGameplayTag EffectTag;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect", meta=(RowType="/Script/TerGame.TerEquipmentEffectRow"))
	FDataTableRowHandle MagnitudeRow;

	/** Matches this tag and its descendants. Only event timings may use event data. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect|Event")
	FGameplayTag EventTag;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Effect|Event")
	FGameplayTagQuery EventTagConditions;

	bool IsEventEffect() const
	{
		return Timing == ETerEquipmentEffectTiming::EventDuration || Timing == ETerEquipmentEffectTiming::EventInstant || Timing == ETerEquipmentEffectTiming::EventStack;
	}
};

/** Static equipment effects. Committed EquipmentInstances own all granted handles. */
UCLASS()
class TERGAME_API UTerItemFragment_EquipmentEffects : public UTerItemFragment
{
	GENERATED_BODY()

public:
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
