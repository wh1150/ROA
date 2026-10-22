// Copyright Epic Games, Inc. All Rights Reserved.

#include "Items/Fragment/TerItemFragment_EquipmentEffects.h"

#include "AbilitySystem/TerGameplayAbility_EquipmentPassive.h"
#include "AbilitySystemComponent.h"
#include "Engine/DataTable.h"
#include "GameplayEffect.h"
#include "GameplayEffectComponents/AssetTagsGameplayEffectComponent.h"
#include "GameplayEffectComponents/TargetTagsGameplayEffectComponent.h"
#include "GameplayEffectComponents/TargetTagRequirementsGameplayEffectComponent.h"
#include "Items/Equipment/TerEquipmentEffectRegistry.h"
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
	// Case-sensitive, deliberately closed description vocabulary.
	const TCHAR* const DescriptionArgumentNames[] = { TEXT("Value"), TEXT("Duration"), TEXT("MaxStack"), TEXT("Event") };

	FFormatNamedArguments GetDescriptionArguments(const FTerEquipmentEffectEntry& Entry,
		const FTerEquipmentEffectRow& Row, const UTerEquipmentEffectRegistry& Registry)
	{
		FFormatNamedArguments Arguments;
		const auto* Registration = Registry.Effects.Find(Entry.EffectTag);
		Arguments.Add(TEXT("Value"), Registration ? Registration->FormatValue(Row.Magnitude) : FText::AsNumber(Row.Magnitude));
		if (!Entry.IsEventEffect()) return Arguments;
		const FText* EventName = Registry.EventDisplayNames.Find(Entry.EventTag);
		if (EventName && !EventName->IsEmpty()) Arguments.Add(TEXT("Event"), *EventName);
		const UGameplayEffect* GE = Registration && Registration->EffectClass
			? Registration->EffectClass->GetDefaultObject<UGameplayEffect>() : nullptr;
		if (!GE) return Arguments;
		if (Entry.Timing == ETerEquipmentEffectTiming::EventDuration || Entry.Timing == ETerEquipmentEffectTiming::EventStack)
		{
			float Duration = 0.0f;
			if (GE->DurationPolicy == EGameplayEffectDurationType::HasDuration &&
				GE->DurationMagnitude.GetStaticMagnitudeIfPossible(1.0f, Duration) && FMath::IsFinite(Duration) && Duration > 0.0f)
			{
				Arguments.Add(TEXT("Duration"), Duration);
			}
		}
		if (Entry.Timing == ETerEquipmentEffectTiming::EventStack && GE->GetStackLimitCount() > 0)
		{
			Arguments.Add(TEXT("MaxStack"), GE->GetStackLimitCount());
		}
		return Arguments;
	}

	FText FormatDescription(const FText& Description, FFormatNamedArguments Arguments)
	{
		const FTextFormat Format(Description);
		TArray<FString> Names;
		Format.GetFormatArgumentNames(Names);
		for (const FString& Name : Names)
		{
			if (!Arguments.Contains(Name)) Arguments.Add(Name, FText::GetEmpty());
		}
		return FText::Format(Format, Arguments);
	}

	bool ValidateEffect(const UGameplayEffect& Effect, const FTerEquipmentEffectEntry& Entry,
		const FGameplayTag SetByCallerTag, FString& OutError)
	{
		const FArrayProperty* ComponentsProperty = FindFProperty<FArrayProperty>(UGameplayEffect::StaticClass(), TEXT("GEComponents"));
		const FObjectPropertyBase* ComponentProperty = ComponentsProperty ? CastField<FObjectPropertyBase>(ComponentsProperty->Inner) : nullptr;
		if (!ComponentsProperty || !ComponentProperty)
		{
			OutError = TEXT("Cannot inspect equipment GE components.");
			return false;
		}
		bool bHasOngoingConditions = false;
		FScriptArrayHelper Components(ComponentsProperty, ComponentsProperty->ContainerPtrToValuePtr<void>(&Effect));
		for (int32 Index = 0; Index < Components.Num(); ++Index)
		{
			const UObject* Component = ComponentProperty->GetObjectPropertyValue(Components.GetRawPtr(Index));
			if (Component && Component->GetClass() == UTargetTagRequirementsGameplayEffectComponent::StaticClass() &&
				Entry.Timing == ETerEquipmentEffectTiming::TagConditional)
			{
				const auto* Requirements = CastChecked<UTargetTagRequirementsGameplayEffectComponent>(Component);
				if (!Requirements->ApplicationTagRequirements.IsEmpty() || !Requirements->RemovalTagRequirements.IsEmpty())
				{
					OutError = TEXT("Conditional equipment GE may use only OngoingTagRequirements, not application/removal requirements.");
					return false;
				}
				bHasOngoingConditions = !Requirements->OngoingTagRequirements.IsEmpty();
			}
			else if (!Component || (Component->GetClass() != UAssetTagsGameplayEffectComponent::StaticClass() &&
				Component->GetClass() != UTargetTagsGameplayEffectComponent::StaticClass()))
			{
				OutError = FString::Printf(TEXT("Equipment GE '%s' has unsupported component '%s' for its timing."),
					*Effect.GetName(), *GetNameSafe(Component ? Component->GetClass() : nullptr));
				return false;
			}
		}
		if (Entry.Timing == ETerEquipmentEffectTiming::TagConditional && !bHasOngoingConditions)
		{
			OutError = TEXT("Conditional equipment GE requires nonempty OngoingTagRequirements.");
			return false;
		}
		const bool bStack = Entry.Timing == ETerEquipmentEffectTiming::EventStack;
		const bool bDuration = Entry.Timing == ETerEquipmentEffectTiming::EventDuration ||
			(bStack && Effect.DurationPolicy == EGameplayEffectDurationType::HasDuration);
		const EGameplayEffectDurationType RequiredDuration = Entry.Timing == ETerEquipmentEffectTiming::EventInstant
			? EGameplayEffectDurationType::Instant : bDuration ? EGameplayEffectDurationType::HasDuration : EGameplayEffectDurationType::Infinite;
		float Duration = 0.0f;
		if (Effect.DurationPolicy != RequiredDuration ||
			(bDuration && (!Effect.DurationMagnitude.GetStaticMagnitudeIfPossible(1.0f, Duration) || !FMath::IsFinite(Duration) || Duration <= 0.0f)) ||
			(bStack ? (Effect.GetStackingType() != EGameplayEffectStackingType::AggregateBySource || Effect.GetStackLimitCount() < 1 ||
				Effect.GetStackExpirationPolicy() != EGameplayEffectStackingExpirationPolicy::ClearEntireStack || Effect.bClearStackOnOverflow || !Effect.OverflowEffects.IsEmpty())
				: Effect.GetStackingType() != EGameplayEffectStackingType::None) ||
			!Effect.Period.IsStatic() || Effect.Period.GetValueAtLevel(1.0f) != 0.0f || !Effect.Executions.IsEmpty())
		{
			OutError = TEXT("Equipment GE duration/stacking must match its timing; stacks require AggregateBySource, a finite positive cap, whole-stack expiration and no overflow effects. Periods/executions are unsupported.");
			return false;
		}
		for (const FGameplayModifierInfo& Modifier : Effect.Modifiers)
		{
			if (!Modifier.Attribute.IsValid() ||
				Modifier.ModifierMagnitude.GetMagnitudeCalculationType() != EGameplayEffectMagnitudeCalculation::SetByCaller ||
				Modifier.ModifierMagnitude.GetSetByCallerFloat().DataTag != SetByCallerTag)
			{
				OutError = TEXT("Equipment modifiers require a valid attribute and the registry's SetByCaller tag; magnitudes come from the selected table row.");
				return false;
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

	return Row;
}

const FTerEquipmentEffectRow* UTerItemFragment_EquipmentEffects::ResolveEffectRow(
	const FTerEquipmentEffectEntry& Entry, const UTerItemDefinition& Definition, FString& OutError) const
{
	if ((!Entry.IsEventEffect() && Entry.Timing != ETerEquipmentEffectTiming::Persistent && Entry.Timing != ETerEquipmentEffectTiming::TagConditional) ||
		(Entry.Target != ETerEquipmentEffectTarget::Self && Entry.Target != ETerEquipmentEffectTarget::EventTarget) ||
		(Entry.IsEventEffect() ? !Entry.EventTag.IsValid() : (Entry.Target != ETerEquipmentEffectTarget::Self || Entry.EventTag.IsValid() || !Entry.EventTagConditions.IsEmpty())))
	{
		OutError = TEXT("Equipment timing/target/event data combination is invalid; event effects require EventTag and persistent effects require Self with no event data.");
		return nullptr;
	}
	if (!Entry.EffectTag.IsValid() || !Entry.MagnitudeRow.DataTable ||
		Entry.MagnitudeRow.DataTable->GetRowStruct() != FTerEquipmentEffectRow::StaticStruct() || Entry.MagnitudeRow.RowName.IsNone())
	{
		OutError = TEXT("Equipment effect requires an effect tag and a row handle to FTerEquipmentEffectRow.");
		return nullptr;
	}
	const auto* Row = Entry.MagnitudeRow.GetRow<FTerEquipmentEffectRow>(TEXT("EquipmentEffects"));
	if (!Row || Definition.GetRowName().IsNone() || Row->ItemRowName != Definition.GetRowName() ||
		Row->EffectTag != Entry.EffectTag || !FMath::IsFinite(Row->Magnitude) || !FMath::IsFinite(Row->CooldownSeconds) ||
		Row->CooldownSeconds < 0.0f || (!Entry.IsEventEffect() && Row->CooldownSeconds != 0.0f))
	{
		OutError = TEXT("Equipment effect row must match ItemRowName/EffectTag, with finite magnitude and nonnegative event-only cooldown.");
		return nullptr;
	}
	return Row;
}

bool UTerItemFragment_EquipmentEffects::ValidateLoadedEffects(const UTerItemDefinition& Definition, FString& OutError) const
{
	if (!GetEquipmentData(Definition, OutError)) return false;
	for (const FTerEquipmentEffectEntry& Entry : Effects)
	{
		if (!ResolveEffectRow(Entry, Definition, OutError)) return false;
		const FTerEquipmentEffectRegistration* Registration = EffectRegistry ? EffectRegistry->ResolveEffect(Entry.EffectTag, OutError) : nullptr;
		if (!Registration)
		{
			if (!EffectRegistry) OutError = TEXT("Equipment effects require a Fragment-scoped effect registry.");
			return false;
		}
		if (!TerItemFragment_EquipmentEffectsPrivate::ValidateEffect(
			*Registration->EffectClass->GetDefaultObject<UGameplayEffect>(), Entry, Registration->SetByCallerTag, OutError)) return false;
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

bool UTerItemFragment_EquipmentEffects::BuildEffectSpecs(UAbilitySystemComponent& AbilitySystem,
	const UTerItemDefinition& Definition, UObject* SourceObject, TArray<FGameplayEffectSpecHandle>& OutSpecs, FString& OutError) const
{
	OutSpecs.Reset();
	if (!ValidateLoadedEffects(Definition, OutError)) return false;
	FGameplayEffectContextHandle EffectContext = AbilitySystem.MakeEffectContext();
	EffectContext.AddSourceObject(SourceObject);
	for (const FTerEquipmentEffectEntry& Entry : Effects)
	{
		const auto* Registration = EffectRegistry->ResolveEffect(Entry.EffectTag, OutError);
		const auto* Row = ResolveEffectRow(Entry, Definition, OutError);
		for (const FGameplayModifierInfo& Modifier : Registration->EffectClass->GetDefaultObject<UGameplayEffect>()->Modifiers)
		{
			if (Entry.Target == ETerEquipmentEffectTarget::Self && !AbilitySystem.HasAttributeSetForAttribute(Modifier.Attribute))
			{
				OutError = TEXT("Equipment GE references an attribute missing from the owner's ASC.");
				OutSpecs.Reset();
				return false;
			}
		}
		if (Entry.IsEventEffect()) continue;
		FGameplayEffectSpecHandle Spec = AbilitySystem.MakeOutgoingSpec(Registration->EffectClass, 1.0f, EffectContext);
		if (!Spec.IsValid())
		{
			OutError = TEXT("Could not build equipment GE spec.");
			OutSpecs.Reset();
			return false;
		}
		Spec.Data->SetSetByCallerMagnitude(Registration->SetByCallerTag, Row->Magnitude);
		OutSpecs.Add(MoveTemp(Spec));
	}
	return true;
}

bool UTerItemFragment_EquipmentEffects::BuildEventEffectSpec(const FTerEquipmentEffectEntry& Entry,
	UAbilitySystemComponent& SourceASC, UAbilitySystemComponent& TargetASC, const UTerItemDefinition& Definition,
	UObject* SourceObject, FGameplayEffectSpecHandle& OutSpec, FString& OutError) const
{
	OutSpec = FGameplayEffectSpecHandle();
	const auto* Row = ResolveEffectRow(Entry, Definition, OutError);
	const auto* Registration = EffectRegistry ? EffectRegistry->ResolveEffect(Entry.EffectTag, OutError) : nullptr;
	if (!Entry.IsEventEffect() || !Row || !Registration) return false;
	const UGameplayEffect* GE = Registration->EffectClass->GetDefaultObject<UGameplayEffect>();
	if (!TerItemFragment_EquipmentEffectsPrivate::ValidateEffect(*GE, Entry, Registration->SetByCallerTag, OutError)) return false;
	for (const FGameplayModifierInfo& Modifier : GE->Modifiers)
	{
		if (!TargetASC.HasAttributeSetForAttribute(Modifier.Attribute))
		{
			OutError = TEXT("Event target ASC is missing a required AttributeSet.");
			return false;
		}
	}
	FGameplayEffectContextHandle Context = SourceASC.MakeEffectContext();
	Context.AddSourceObject(SourceObject);
	OutSpec = SourceASC.MakeOutgoingSpec(Registration->EffectClass, 1.0f, Context);
	if (!OutSpec.IsValid()) { OutError = TEXT("Could not build event GE spec."); return false; }
	OutSpec.Data->SetSetByCallerMagnitude(Registration->SetByCallerTag, Row->Magnitude);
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
	for (const FTerEquipmentEffectEntry& Entry : Effects)
	{
		const auto* Registration = EffectRegistry ? EffectRegistry->ResolveEffect(Entry.EffectTag, Error) : nullptr;
		if (!EffectRegistry) Error = TEXT("Equipment effects require a Fragment-scoped registry.");
		if (!Registration || !ResolveEffectRow(Entry, OwnerDefinition, Error) ||
			!TerItemFragment_EquipmentEffectsPrivate::ValidateEffect(*Registration->EffectClass->GetDefaultObject<UGameplayEffect>(), Entry, Registration->SetByCallerTag, Error))
		{
			Context.AddError(FText::FromString(Error));
			Result = EDataValidationResult::Invalid;
		}
		if (const auto* Row = ResolveEffectRow(Entry, OwnerDefinition, Error); Row && EffectRegistry && !Row->Description.IsEmpty())
		{
			const auto Arguments = TerItemFragment_EquipmentEffectsPrivate::GetDescriptionArguments(Entry, *Row, *EffectRegistry);
			TArray<FString> Names;
			FTextFormat(Row->Description).GetFormatArgumentNames(Names);
			for (const FString& Name : Names)
			{
				bool bKnown = false;
				for (const TCHAR* Known : TerItemFragment_EquipmentEffectsPrivate::DescriptionArgumentNames)
				{
					bKnown |= Name.Equals(Known, ESearchCase::CaseSensitive);
				}
				if (!bKnown || !Arguments.Contains(Name))
				{
					Context.AddWarning(FText::FromString(FString::Printf(
						TEXT("Equipment description row '%s': argument '%s' is %s; displayed as empty."),
						*Entry.MagnitudeRow.RowName.ToString(), *Name, bKnown ? TEXT("unavailable for this effect") : TEXT("unknown"))));
				}
			}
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
	const UTerItemDefinition* Definition = Instance.GetDefinition();
	const FTerEquipmentRow* Data = Definition ? GetEquipmentData(*Definition, Error) : nullptr;
	if (!Data)
	{
		UE_LOG(LogTer, Warning, TEXT("Cannot build equipment info for '%s': %s"), *GetNameSafe(Definition), *Error);
		return;
	}
	FTerItemInfoRow& PowerRow = OutRows.AddDefaulted_GetRef();
	PowerRow.KeyTag = TerItemTags::Info_PowerCost;
	PowerRow.Label = NSLOCTEXT("TerItemInfo", "PowerCost", "Power cost");
	PowerRow.Value = FText::AsNumber(Data->PowerCost);
	for (const FTerEquipmentEffectEntry& Entry : Effects)
	{
		const auto* Row = ResolveEffectRow(Entry, *Definition, Error);
		if (!Row || !EffectRegistry)
		{
			UE_LOG(LogTer, Warning, TEXT("Cannot build equipment effect info: %s"), *Error);
			continue;
		}
		FTerItemInfoRow& Info = OutRows.AddDefaulted_GetRef();
		Info.KeyTag = Entry.EffectTag;
		Info.bUseDescription = !Row->Description.IsEmpty();
		if (Info.bUseDescription)
		{
			Info.Description = TerItemFragment_EquipmentEffectsPrivate::FormatDescription(Row->Description,
				TerItemFragment_EquipmentEffectsPrivate::GetDescriptionArguments(Entry, *Row, *EffectRegistry));
		}
		else
		{
			Info.Label = EffectRegistry->GetEffectDisplayName(Entry.EffectTag);
			const auto* Registration = EffectRegistry->Effects.Find(Entry.EffectTag);
			Info.Value = Registration ? Registration->FormatValue(Row->Magnitude) : FText::AsNumber(Row->Magnitude);
		}
	}
}
