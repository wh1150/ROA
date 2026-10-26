// Copyright Epic Games, Inc. All Rights Reserved.

#include "Items/Equipment/TerEquipmentEffectSource.h"
#include "Items/TerItemActionTypes.h"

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

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerEquipmentEffectSource)

namespace TerEquipmentEffectSourcePrivate
{
	// Case-sensitive, deliberately closed description vocabulary.
	const TCHAR* const DescriptionArgumentNames[] = {TEXT("Value"), TEXT("Duration"), TEXT("MaxStack"), TEXT("Event")};

	FFormatNamedArguments GetDescriptionArguments(const FTerEquipmentEffectDefinition& Entry,
	                                              const UTerEquipmentEffectRegistry& Registry)
	{
		FFormatNamedArguments Arguments;
		const auto* Registration = Registry.Effects.Find(Entry.EffectTag);
		Arguments.Add(TEXT("Value"), Registration
		                             ? Registration->FormatValue(Entry.Magnitude)
		                             : FText::AsNumber(Entry.Magnitude));
		if (!TerEquipmentEffects::IsEventEffect(Entry.Timing)) return Arguments;
		const FText* EventName = Registry.EventDisplayNames.Find(Entry.EventTag);
		if (EventName && !EventName->IsEmpty()) Arguments.Add(TEXT("Event"), *EventName);
		const UGameplayEffect* GE = Registration && Registration->EffectClass
			                            ? Registration->EffectClass->GetDefaultObject<UGameplayEffect>()
			                            : nullptr;
		if (!GE) return Arguments;
		if (Entry.Timing == ETerEquipmentEffectTiming::EventDuration || Entry.Timing ==
			ETerEquipmentEffectTiming::EventStack)
		{
			float Duration = 0.0f;
			if (GE->DurationPolicy == EGameplayEffectDurationType::HasDuration &&
				GE->DurationMagnitude.GetStaticMagnitudeIfPossible(1.0f, Duration) && FMath::IsFinite(Duration) &&
				Duration > 0.0f)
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

	bool ValidateEffect(const UGameplayEffect& Effect, const FTerEquipmentEffectDefinition& Entry,
	                    const FGameplayTag SetByCallerTag, FString& OutError)
	{
		const FArrayProperty* ComponentsProperty = FindFProperty<FArrayProperty>(
			UGameplayEffect::StaticClass(), TEXT("GEComponents"));
		const FObjectPropertyBase* ComponentProperty = ComponentsProperty
			                                               ? CastField<FObjectPropertyBase>(ComponentsProperty->Inner)
			                                               : nullptr;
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
				if (!Requirements->ApplicationTagRequirements.IsEmpty() || !Requirements->RemovalTagRequirements.
					IsEmpty())
				{
					OutError = TEXT(
						"Conditional equipment GE may use only OngoingTagRequirements, not application/removal requirements.");
					return false;
				}
				bHasOngoingConditions = !Requirements->OngoingTagRequirements.IsEmpty();
			}
			else if (!Component || (Component->GetClass() != UAssetTagsGameplayEffectComponent::StaticClass() &&
				Component->GetClass() != UTargetTagsGameplayEffectComponent::StaticClass()))
			{
				OutError = FString::Printf(TEXT("Equipment GE '%s' has unsupported component '%s' for its timing."),
				                           *Effect.GetName(),
				                           *GetNameSafe(Component ? Component->GetClass() : nullptr));
				return false;
			}
		}
		if (Entry.Timing == ETerEquipmentEffectTiming::TagConditional && !bHasOngoingConditions)
		{
			OutError = TEXT("Conditional equipment GE requires nonempty OngoingTagRequirements.");
			return false;
		}
		const bool bStack = Entry.Timing == ETerEquipmentEffectTiming::EventStack;
		EGameplayEffectDurationType RequiredDuration;
		switch (Entry.Timing)
		{
		case ETerEquipmentEffectTiming::Persistent:
		case ETerEquipmentEffectTiming::TagConditional:
			RequiredDuration = EGameplayEffectDurationType::Infinite;
			break;
		case ETerEquipmentEffectTiming::EventInstant:
			RequiredDuration = EGameplayEffectDurationType::Instant;
			break;
		case ETerEquipmentEffectTiming::EventDuration:
			RequiredDuration = EGameplayEffectDurationType::HasDuration;
			break;
		case ETerEquipmentEffectTiming::EventStack:
			if (Effect.DurationPolicy != EGameplayEffectDurationType::Infinite &&
				Effect.DurationPolicy != EGameplayEffectDurationType::HasDuration)
			{
				OutError = FString::Printf(TEXT("DurationPolicy is %s; EventStack requires Infinite or HasDuration."),
					*UEnum::GetValueAsString(Effect.DurationPolicy));
				return false;
			}
			RequiredDuration = Effect.DurationPolicy;
			break;
		default:
			OutError = TEXT("Unsupported equipment effect timing.");
			return false;
		}
		if (Effect.DurationPolicy != RequiredDuration)
		{
			OutError = FString::Printf(TEXT("DurationPolicy is %s; expected %s."),
				*UEnum::GetValueAsString(Effect.DurationPolicy), *UEnum::GetValueAsString(RequiredDuration));
			return false;
		}
		const bool bDuration = Effect.DurationPolicy == EGameplayEffectDurationType::HasDuration;
		if (bDuration)
		{
			float Duration = 0.0f;
			if (!Effect.DurationMagnitude.GetStaticMagnitudeIfPossible(1.0f, Duration))
			{
				OutError = TEXT("DurationMagnitude must use ScalableFloat evaluated at level 1; SetByCaller/attribute/MMC duration is unsupported.");
				return false;
			}
			if (!FMath::IsFinite(Duration) || Duration <= 0.0f)
			{
				OutError = FString::Printf(TEXT("DurationMagnitude at level 1 is %g; expected a finite value > 0."), Duration);
				return false;
			}
		}
		const EGameplayEffectStackingType RequiredStacking = bStack
			? EGameplayEffectStackingType::AggregateBySource : EGameplayEffectStackingType::None;
		if (Effect.GetStackingType() != RequiredStacking)
		{
			OutError = FString::Printf(TEXT("StackingType is %s; expected %s."),
				*UEnum::GetValueAsString(Effect.GetStackingType()), *UEnum::GetValueAsString(RequiredStacking));
			return false;
		}
		if (bStack)
		{
			if (Effect.GetStackLimitCount() < 1)
			{
				OutError = FString::Printf(TEXT("StackLimitCount is %d; expected >= 1."), Effect.GetStackLimitCount());
				return false;
			}
			if (bDuration && Effect.GetStackExpirationPolicy() != EGameplayEffectStackingExpirationPolicy::ClearEntireStack)
			{
				OutError = FString::Printf(TEXT("StackExpirationPolicy is %s; timed stacks require ClearEntireStack."),
					*UEnum::GetValueAsString(Effect.GetStackExpirationPolicy()));
				return false;
			}
			if (Effect.bClearStackOnOverflow)
			{
				OutError = TEXT("bClearStackOnOverflow must be false to preserve equipment stack ownership.");
				return false;
			}
			if (!Effect.OverflowEffects.IsEmpty())
			{
				OutError = FString::Printf(TEXT("OverflowEffects has %d entries; expected none."), Effect.OverflowEffects.Num());
				return false;
			}
		}
		if (Effect.DurationPolicy != EGameplayEffectDurationType::Instant)
		{
			if (!Effect.Period.IsStatic())
			{
				OutError = TEXT("Period must be a constant 0 without a curve; periodic effects are unsupported.");
				return false;
			}
			const float Period = Effect.Period.GetValueAtLevel(1.0f);
			if (Period != 0.0f)
			{
				OutError = FString::Printf(TEXT("Period is %g; expected 0."), Period);
				return false;
			}
		}
		if (!Effect.Executions.IsEmpty())
		{
			OutError = FString::Printf(TEXT("Executions has %d entries; executions are unsupported."), Effect.Executions.Num());
			return false;
		}
		for (const FGameplayModifierInfo& Modifier : Effect.Modifiers)
		{
			if (!Modifier.Attribute.IsValid() ||
				Modifier.ModifierMagnitude.GetMagnitudeCalculationType() !=
				EGameplayEffectMagnitudeCalculation::SetByCaller ||
				Modifier.ModifierMagnitude.GetSetByCallerFloat().DataTag != SetByCallerTag)
			{
				OutError = TEXT(
					"Equipment modifiers require a valid attribute and the registry's SetByCaller tag; magnitudes come from the selected table row.");
				return false;
			}
		}
		return true;
	}

	bool ValidateEntry(const FTerEquipmentEffectDefinition& Entry, const UTerEquipmentEffectRegistry* Registry,
		FString& OutError)
	{
		const auto Validate = [&]()
		{
			if (!TerEquipmentEffects::IsEventEffect(Entry.Timing) && Entry.bMatchEquippedBurstNumber)
			{
				OutError = TEXT("Persistent equipment effects cannot use MatchEquippedBurstNumber.");
				return false;
			}
			if ((!TerEquipmentEffects::IsEventEffect(Entry.Timing) && Entry.Timing != ETerEquipmentEffectTiming::Persistent && Entry.Timing !=
					ETerEquipmentEffectTiming::TagConditional) ||
				(Entry.Target != ETerEquipmentEffectTarget::Self && Entry.Target != ETerEquipmentEffectTarget::EventTarget) ||
				(TerEquipmentEffects::IsEventEffect(Entry.Timing)
					 ? !Entry.EventTag.IsValid()
					 : (Entry.Target != ETerEquipmentEffectTarget::Self || Entry.EventTag.IsValid() || !Entry.EventTagConditions
						 .IsEmpty())))
			{
				OutError = TEXT(
					"Equipment timing/target/event data combination is invalid; event effects require EventTag and persistent effects require Self with no event data.");
				return false;
			}
			if (!Entry.EffectTag.IsValid() || !FMath::IsFinite(Entry.Magnitude) ||
				!FMath::IsFinite(Entry.CooldownSeconds) || Entry.CooldownSeconds < 0.0f ||
				(!TerEquipmentEffects::IsEventEffect(Entry.Timing) && Entry.CooldownSeconds != 0.0f))
			{
				OutError = TEXT("Effect requires a valid EffectTag, finite Magnitude and finite nonnegative event-only CooldownSeconds.");
				return false;
			}
			if (!Registry)
			{
				OutError = TEXT("An effect registry is required.");
				return false;
			}
			const auto* Registration = Registry->ResolveEffect(Entry.EffectTag, OutError);
			return Registration && ValidateEffect(*Registration->EffectClass->GetDefaultObject<UGameplayEffect>(),
				Entry, Registration->SetByCallerTag, OutError);
		};
		if (Validate()) return true;
		const auto* Registration = Registry ? Registry->Effects.Find(Entry.EffectTag) : nullptr;
		OutError = FString::Printf(TEXT("%s: effect '%s', timing %s, GE '%s': %s"),
			*Entry.SourceLabel, *Entry.EffectTag.ToString(), *UEnum::GetValueAsString(Entry.Timing),
			*GetNameSafe(Registration ? Registration->EffectClass.Get() : nullptr), *OutError);
		return false;
	}
}

FTerEquipmentEffectDefinition FTerEquipmentEffectDefinition::FromRow(
	const FTerEquipmentEffectEntry& Entry, const FTerEquipmentEffectRow& Row)
{
	FTerEquipmentEffectDefinition Result;
	Result.Timing = Entry.Timing;
	Result.Target = Entry.Target;
	Result.EventTag = Entry.EventTag;
	Result.EventTagConditions = Entry.EventTagConditions;
	Result.bMatchEquippedBurstNumber = Entry.bMatchEquippedBurstNumber;
	Result.EffectTag = Row.EffectTag;
	Result.Magnitude = Row.Magnitude;
	Result.CooldownSeconds = Row.CooldownSeconds;
	Result.Description = Row.Description;
	Result.SourceLabel = FString::Printf(TEXT("%s row '%s'"),
		*GetPathNameSafe(Entry.MagnitudeRow.DataTable), *Entry.MagnitudeRow.RowName.ToString());
	return Result;
}

bool FTerEquipmentEffectSource::ValidateLoadedEffects(FString& OutError) const
{
	for (const FTerEquipmentEffectDefinition& Entry : Effects)
	{
		if (SetTag.IsValid() && Entry.bMatchEquippedBurstNumber)
		{
			OutError = TEXT("Set stages cannot match an equipped burst number.");
			return false;
		}
		if (!TerEquipmentEffectSourcePrivate::ValidateEntry(Entry, EffectRegistry, OutError)) return false;
	}
	for (const TSoftClassPtr<UTerGameplayAbility_EquipmentPassive>& Ability : PassiveAbilities)
	{
		if (!Ability.Get() || Ability.Get()->HasAnyClassFlags(CLASS_Abstract))
		{
			OutError = TEXT("Equipment passive class is missing, abstract or not loaded by the Equipped bundle.");
			return false;
		}
		if (!Ability.Get()->GetDefaultObject<UTerGameplayAbility_EquipmentPassive>()->ValidateEquipmentData(ItemRowName, SetTag, OutError)) return false;
	}
	return true;
}

bool FTerEquipmentEffectSource::BuildEffectSpecs(UAbilitySystemComponent& AbilitySystem,
                                                 UObject* SourceObject, TArray<FGameplayEffectSpecHandle>& OutSpecs,
                                                 FString& OutError) const
{
	OutSpecs.Reset();
	if (!ValidateLoadedEffects(OutError)) return false;
	FGameplayEffectContextHandle EffectContext = AbilitySystem.MakeEffectContext();
	EffectContext.AddSourceObject(SourceObject);
	for (const FTerEquipmentEffectDefinition& Entry : Effects)
	{
		const auto* Registration = EffectRegistry->ResolveEffect(Entry.EffectTag, OutError);
		for (const FGameplayModifierInfo& Modifier : Registration->EffectClass->GetDefaultObject<UGameplayEffect>()->
		                                                           Modifiers)
		{
			if (Entry.Target == ETerEquipmentEffectTarget::Self && !AbilitySystem.HasAttributeSetForAttribute(
				Modifier.Attribute))
			{
				OutError = TEXT("Equipment GE references an attribute missing from the owner's ASC.");
				OutSpecs.Reset();
				return false;
			}
		}
		if (TerEquipmentEffects::IsEventEffect(Entry.Timing)) continue;
		FGameplayEffectSpecHandle Spec = AbilitySystem.MakeOutgoingSpec(Registration->EffectClass, 1.0f, EffectContext);
		if (!Spec.IsValid())
		{
			OutError = TEXT("Could not build equipment GE spec.");
			OutSpecs.Reset();
			return false;
		}
		Spec.Data->SetSetByCallerMagnitude(Registration->SetByCallerTag, Entry.Magnitude);
		OutSpecs.Add(MoveTemp(Spec));
	}
	return true;
}

bool FTerEquipmentEffectSource::BuildEventEffectSpec(const FTerEquipmentEffectDefinition& Entry,
                                                     UAbilitySystemComponent& SourceASC,
                                                     UAbilitySystemComponent& TargetASC,
                                                     UObject* SourceObject, FGameplayEffectSpecHandle& OutSpec,
                                                     FString& OutError) const
{
	OutSpec = FGameplayEffectSpecHandle();
	if (!TerEquipmentEffects::IsEventEffect(Entry.Timing))
	{
		OutError = TEXT("Cannot build an event spec for a non-event effect.");
		return false;
	}
	if (!TerEquipmentEffectSourcePrivate::ValidateEntry(Entry, EffectRegistry, OutError)) return false;
	const auto* Registration = EffectRegistry->ResolveEffect(Entry.EffectTag, OutError);
	const UGameplayEffect* GE = Registration->EffectClass->GetDefaultObject<UGameplayEffect>();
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
	if (!OutSpec.IsValid())
	{
		OutError = TEXT("Could not build event GE spec.");
		return false;
	}
	OutSpec.Data->SetSetByCallerMagnitude(Registration->SetByCallerTag, Entry.Magnitude);
	return true;
}

#if WITH_EDITOR
EDataValidationResult FTerEquipmentEffectSource::ValidateData(FDataValidationContext& Context) const
{
	EDataValidationResult Result = EDataValidationResult::Valid;
	FString Error;
	for (const FTerEquipmentEffectDefinition& Entry : Effects)
	{
		if (SetTag.IsValid() && Entry.bMatchEquippedBurstNumber)
		{
			Context.AddError(FText::FromString(TEXT("Set stages cannot match an equipped burst number.")));
			Result = EDataValidationResult::Invalid;
		}
		if (!TerEquipmentEffectSourcePrivate::ValidateEntry(Entry, EffectRegistry, Error))
		{
			Context.AddError(FText::FromString(Error));
			Result = EDataValidationResult::Invalid;
		}
		if (EffectRegistry && !Entry.Description.IsEmpty())
		{
			const auto Arguments = TerEquipmentEffectSourcePrivate::GetDescriptionArguments(
				Entry, *EffectRegistry);
			TArray<FString> Names;
			FTextFormat(Entry.Description).GetFormatArgumentNames(Names);
			for (const FString& Name : Names)
			{
				bool bKnown = false;
				for (const TCHAR* Known : TerEquipmentEffectSourcePrivate::DescriptionArgumentNames)
				{
					bKnown |= Name.Equals(Known, ESearchCase::CaseSensitive);
				}
				if (!bKnown || !Arguments.Contains(Name))
				{
					Context.AddWarning(FText::FromString(FString::Printf(
						TEXT("Equipment description '%s': argument '%s' is %s; displayed as empty."),
						*Entry.SourceLabel, *Name,
						bKnown ? TEXT("unavailable for this effect") : TEXT("unknown"))));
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
		else
		{
			// Authoring only: resolve soft classes to validate their selected script rows.
			UClass* Class = Ability.LoadSynchronous();
			if (!Class || Class->HasAnyClassFlags(CLASS_Abstract) ||
				!Class->GetDefaultObject<UTerGameplayAbility_EquipmentPassive>()->ValidateEquipmentData(ItemRowName, SetTag, Error))
			{
				Context.AddError(FText::FromString(Error.IsEmpty() ? TEXT("Invalid equipment passive class.") : Error));
				Result = EDataValidationResult::Invalid;
			}
			else if (Class->GetDefaultObject<UTerGameplayAbility_EquipmentPassive>()->IsDataValid(Context) == EDataValidationResult::Invalid)
			{
				Result = EDataValidationResult::Invalid;
			}
		}
	}
	return Result;
}
#endif

void FTerEquipmentEffectSource::GetInfoRows(TArray<FTerItemInfoRow>& OutRows) const
{
	for (const auto& Ability : PassiveAbilities)
	{
		if (UClass* Class = Ability.Get()) Class->GetDefaultObject<UTerGameplayAbility_EquipmentPassive>()->GetEquipmentInfoRows(ItemRowName, SetTag, OutRows);
	}
	FString Error;
	for (const FTerEquipmentEffectDefinition& Entry : Effects)
	{
		if (!TerEquipmentEffectSourcePrivate::ValidateEntry(Entry, EffectRegistry, Error))
		{
			UE_LOG(LogTer, Warning, TEXT("Cannot build equipment effect info: %s"), *Error);
			continue;
		}
		FTerItemInfoRow& Info = OutRows.AddDefaulted_GetRef();
		Info.KeyTag = Entry.EffectTag;
		Info.bUseDescription = !Entry.Description.IsEmpty();
		if (Info.bUseDescription)
		{
			Info.Description = TerEquipmentEffectSourcePrivate::FormatDescription(Entry.Description,
				TerEquipmentEffectSourcePrivate::GetDescriptionArguments(Entry, *EffectRegistry));
			const auto* Registration = EffectRegistry->Effects.Find(Entry.EffectTag);
			if (!Info.Description.IsEmpty() && Registration && !Registration->DisplayName.IsEmpty()) Info.Description = FText::Format(
				NSLOCTEXT("TerItemInfo", "NamedEffectDescription", "{0}: {1}"),
				Registration->DisplayName, Info.Description);
		}
		else
		{
			Info.Label = EffectRegistry->GetEffectDisplayName(Entry.EffectTag);
			const auto* Registration = EffectRegistry->Effects.Find(Entry.EffectTag);
			Info.Value = Registration ? Registration->FormatValue(Entry.Magnitude) : FText::AsNumber(Entry.Magnitude);
		}
	}
}
