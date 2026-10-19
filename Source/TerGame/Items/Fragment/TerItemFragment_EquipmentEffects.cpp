// Copyright Epic Games, Inc. All Rights Reserved.

#include "Items/Fragment/TerItemFragment_EquipmentEffects.h"

#include "AbilitySystem/TerGameplayAbility_EquipmentPassive.h"
#include "AbilitySystemComponent.h"
#include "Engine/DataTable.h"
#include "GameplayEffect.h"
#include "GameplayEffectComponents/AssetTagsGameplayEffectComponent.h"
#include "GameplayEffectComponents/TargetTagsGameplayEffectComponent.h"
#include "Items/Fragment/TerItemFragment_Equippable.h"
#include "Items/TerItemDefinition.h"
#include "Items/TerItemInstance.h"
#include "TerLogChannels.h"
#include "Items/TerItemRowData.h"
#include "Items/TerItemTags.h"
#include "UObject/UnrealType.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerItemFragment_EquipmentEffects)

namespace TerItemFragment_EquipmentEffectsPrivate
{
	TMap<FGameplayTag, float> GetStatMagnitudes(const FTerEquipmentRow& Row)
	{
		return {
			{TerItemTags::Data_Equipment_AttackPower, Row.AttackPower},
			{TerItemTags::Data_Equipment_ImpactPower, Row.ImpactPower},
			{TerItemTags::Data_Equipment_MaxHealth, Row.MaxHealth},
			{TerItemTags::Data_Equipment_MaxPoise, Row.MaxPoise},
			{TerItemTags::Data_Equipment_MaxRegenerativeArmor, Row.MaxRegenerativeArmor}
		};
	}

	bool ValidateStatEffect(const UGameplayEffect& Effect, const TMap<FGameplayTag, float>& Magnitudes, FString& OutError)
	{
		// UE 5.8 exposes individual FindComponent calls, but no public array accessor.
		const FArrayProperty* ComponentsProperty = FindFProperty<FArrayProperty>(UGameplayEffect::StaticClass(), TEXT("GEComponents"));
		const FObjectPropertyBase* ComponentProperty = ComponentsProperty ? CastField<FObjectPropertyBase>(ComponentsProperty->Inner) : nullptr;
		if (!ComponentsProperty || !ComponentProperty)
		{
			OutError = TEXT("Cannot inspect equipment stat GE components.");
			return false;
		}
		FScriptArrayHelper Components(ComponentsProperty, ComponentsProperty->ContainerPtrToValuePtr<void>(&Effect));
		for (int32 Index = 0; Index < Components.Num(); ++Index)
		{
			const UObject* Component = ComponentProperty->GetObjectPropertyValue(Components.GetRawPtr(Index));
			// Exact classes: custom subclasses could introduce application conditions or side effects.
			if (!Component || (Component->GetClass() != UAssetTagsGameplayEffectComponent::StaticClass() &&
				Component->GetClass() != UTargetTagsGameplayEffectComponent::StaticClass()))
			{
				OutError = FString::Printf(TEXT("Equipment stat GE '%s' has unsupported component '%s'; only AssetTags and TargetTags are allowed."),
					*Effect.GetName(), *GetNameSafe(Component ? Component->GetClass() : nullptr));
				return false;
			}
		}
		if (Effect.DurationPolicy != EGameplayEffectDurationType::Infinite ||
			Effect.GetStackingType() != EGameplayEffectStackingType::None ||
			!Effect.Period.IsStatic() || Effect.Period.GetValueAtLevel(1.0f) != 0.0f || !Effect.Executions.IsEmpty())
		{
			OutError = FString::Printf(TEXT("Equipment stat GE '%s' must be Infinite, non-stacking, non-periodic and contain no executions."), *Effect.GetName());
			return false;
		}
		for (const FGameplayModifierInfo& Modifier : Effect.Modifiers)
		{
			if (Modifier.ModifierMagnitude.GetMagnitudeCalculationType() == EGameplayEffectMagnitudeCalculation::SetByCaller)
			{
				const FSetByCallerFloat& Caller = Modifier.ModifierMagnitude.GetSetByCallerFloat();
				if (!Magnitudes.Contains(Caller.DataTag))
				{
					OutError = FString::Printf(TEXT("Equipment stat GE '%s' uses an unsupported SetByCaller key; use the fixed Ter.Item.Data.Equipment stat tags."), *Effect.GetName());
					return false;
				}
			}
		}
		return true;
	}
}

const FTerEquipmentRow* UTerItemFragment_EquipmentEffects::GetEquipmentData(const UTerItemDefinition& Definition, FString& OutError) const
{
	if (!EquipmentTable || EquipmentTable->GetRowStruct() != FTerEquipmentRow::StaticStruct() || Definition.GetRowName().IsNone())
	{
		OutError = TEXT("EquipmentEffects requires an EquipmentTable of FTerEquipmentRow and a common RowName.");
		return nullptr;
	}
	const FTerEquipmentRow* Row = EquipmentTable->FindRow<FTerEquipmentRow>(Definition.GetRowName(), TEXT("EquipmentEffects"), false);
	if (!Row)
	{
		OutError = FString::Printf(TEXT("Equipment row '%s' is missing in '%s'."), *Definition.GetRowName().ToString(), *EquipmentTable->GetName());
		return nullptr;
	}
	if (!FMath::IsFinite(Row->PowerCost) || Row->PowerCost < 0.0f)
	{
		OutError = TEXT("Equipment PowerCost must be finite and nonnegative.");
		return nullptr;
	}
	for (const auto& Pair : TerItemFragment_EquipmentEffectsPrivate::GetStatMagnitudes(*Row))
	{
		if (!FMath::IsFinite(Pair.Value))
		{
			OutError = TEXT("Equipment stat values must be finite.");
			return nullptr;
		}
	}
	return Row;
}

bool UTerItemFragment_EquipmentEffects::ValidateLoadedEffects(const UTerItemDefinition& Definition, FString& OutError) const
{
	const FTerEquipmentRow* Row = GetEquipmentData(Definition, OutError);
	if (!Row)
	{
		return false;
	}
	const TMap<FGameplayTag, float> Magnitudes = TerItemFragment_EquipmentEffectsPrivate::GetStatMagnitudes(*Row);
	for (const TSoftClassPtr<UGameplayEffect>& Effect : StatEffects)
	{
		UClass* EffectClass = Effect.Get();
		if (!EffectClass || EffectClass->HasAnyClassFlags(CLASS_Abstract))
		{
			OutError = TEXT("Equipment stat GE class is missing, abstract or not loaded by the Equipped bundle.");
			return false;
		}
		if (!TerItemFragment_EquipmentEffectsPrivate::ValidateStatEffect(*EffectClass->GetDefaultObject<UGameplayEffect>(), Magnitudes, OutError))
		{
			return false;
		}
	}
	for (const TSoftClassPtr<UTerGameplayAbility_EquipmentPassive>& Ability : PassiveAbilities)
	{
		if (!Ability.Get() || Ability.Get()->HasAnyClassFlags(CLASS_Abstract))
		{
			OutError = TEXT("Equipment passive class is missing, abstract or not loaded by the Equipped bundle.");
			return false;
		}
	}
	return true;
}

bool UTerItemFragment_EquipmentEffects::BuildStatEffectSpecs(UAbilitySystemComponent& AbilitySystem,
	const UTerItemDefinition& Definition, UObject* SourceObject, TArray<FGameplayEffectSpecHandle>& OutSpecs, FString& OutError) const
{
	OutSpecs.Reset();
	if (!ValidateLoadedEffects(Definition, OutError))
	{
		return false;
	}
	const FTerEquipmentRow* Row = GetEquipmentData(Definition, OutError);
	const TMap<FGameplayTag, float> Magnitudes = TerItemFragment_EquipmentEffectsPrivate::GetStatMagnitudes(*Row);
	FGameplayEffectContextHandle EffectContext = AbilitySystem.MakeEffectContext();
	EffectContext.AddSourceObject(SourceObject);
	for (const TSoftClassPtr<UGameplayEffect>& Effect : StatEffects)
	{
		for (const FGameplayModifierInfo& Modifier : Effect.Get()->GetDefaultObject<UGameplayEffect>()->Modifiers)
		{
			if (!Modifier.Attribute.IsValid() || !AbilitySystem.HasAttributeSetForAttribute(Modifier.Attribute))
			{
				OutError = TEXT("Equipment stat GE references an attribute missing from the owner's ASC.");
				return false;
			}
		}
		FGameplayEffectSpecHandle Spec = AbilitySystem.MakeOutgoingSpec(Effect.Get(), 1.0f, EffectContext);
		if (!Spec.IsValid())
		{
			OutError = TEXT("Could not build equipment stat GE spec.");
			return false;
		}
		for (const auto& Pair : Magnitudes)
		{
			Spec.Data->SetSetByCallerMagnitude(Pair.Key, Pair.Value);
		}
		OutSpecs.Add(MoveTemp(Spec));
	}
	return true;
}

#if WITH_EDITOR
EDataValidationResult UTerItemFragment_EquipmentEffects::ValidateFragment(const UTerItemDefinition& OwnerDefinition, FDataValidationContext& Context) const
{
	EDataValidationResult Result = EDataValidationResult::Valid;
	FString Error;
	if (!OwnerDefinition.FindFragment<UTerItemFragment_Equippable>() || !GetEquipmentData(OwnerDefinition, Error))
	{
		Context.AddError(FText::FromString(Error.IsEmpty() ? TEXT("EquipmentEffects requires an Equippable Fragment.") : Error));
		Result = EDataValidationResult::Invalid;
	}
	for (const TSoftClassPtr<UGameplayEffect>& Effect : StatEffects)
	{
		if (Effect.IsNull())
		{
			Context.AddError(FText::FromString(TEXT("Equipment stat GE class must be set.")));
			Result = EDataValidationResult::Invalid;
		}
	}
	for (const TSoftClassPtr<UTerGameplayAbility_EquipmentPassive>& Ability : PassiveAbilities)
	{
		if (Ability.IsNull())
		{
			Context.AddError(FText::FromString(TEXT("Equipment passive ability class must be set.")));
			Result = EDataValidationResult::Invalid;
		}
	}
	return Result;
}
#endif

void UTerItemFragment_EquipmentEffects::GetInfoRows(const UTerItemInstance& Instance, TArray<FTerItemInfoRow>& OutRows, const FTerItemInfoContext& Context) const
{
	FString Error;
	const FTerEquipmentRow* Data = Instance.GetDefinition() ? GetEquipmentData(*Instance.GetDefinition(), Error) : nullptr;
	if (!Data)
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot build equipment info for '%s': %s"), *GetNameSafe(Instance.GetDefinition()), *Error);
		return;
	}
	{
		FTerItemInfoRow& Row = OutRows.AddDefaulted_GetRef();
		Row.KeyTag = TerItemTags::Info_PowerCost;
		Row.Label = NSLOCTEXT("TerItemInfo", "PowerCost", "Power cost");
		Row.Value = FText::AsNumber(Data->PowerCost);
	}
	{
		FTerItemInfoRow& Row = OutRows.AddDefaulted_GetRef();
		Row.KeyTag = TerItemTags::Data_Equipment_AttackPower;
		Row.Label = NSLOCTEXT("TerItemInfo", "AttackPower", "Attack power");
		Row.Value = FText::AsNumber(Data->AttackPower);
	}
	{
		FTerItemInfoRow& Row = OutRows.AddDefaulted_GetRef();
		Row.KeyTag = TerItemTags::Data_Equipment_ImpactPower;
		Row.Label = NSLOCTEXT("TerItemInfo", "ImpactPower", "Impact power");
		Row.Value = FText::AsNumber(Data->ImpactPower);
	}
	{
		FTerItemInfoRow& Row = OutRows.AddDefaulted_GetRef();
		Row.KeyTag = TerItemTags::Data_Equipment_MaxHealth;
		Row.Label = NSLOCTEXT("TerItemInfo", "MaxHealth", "Max health");
		Row.Value = FText::AsNumber(Data->MaxHealth);
	}
	{
		FTerItemInfoRow& Row = OutRows.AddDefaulted_GetRef();
		Row.KeyTag = TerItemTags::Data_Equipment_MaxPoise;
		Row.Label = NSLOCTEXT("TerItemInfo", "MaxPoise", "Max poise");
		Row.Value = FText::AsNumber(Data->MaxPoise);
	}
	{
		FTerItemInfoRow& Row = OutRows.AddDefaulted_GetRef();
		Row.KeyTag = TerItemTags::Data_Equipment_MaxRegenerativeArmor;
		Row.Label = NSLOCTEXT("TerItemInfo", "MaxRegenerativeArmor", "Max regenerative armor");
		Row.Value = FText::AsNumber(Data->MaxRegenerativeArmor);
	}
}
