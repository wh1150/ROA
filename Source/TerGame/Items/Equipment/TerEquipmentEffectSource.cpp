// Copyright Epic Games, Inc. All Rights Reserved.

#include "Items/Equipment/TerEquipmentEffectSource.h"
#include "Items/TerItemActionTypes.h"
#include "Items/Equipment/TerEquipmentValidation.h"

#include "AbilitySystem/TerGameplayAbility_EquipmentPassive.h"
#include "AbilitySystemComponent.h"
#include "Engine/DataTable.h"
#include "GameplayEffect.h"
#include "GameplayEffectComponents/AssetTagsGameplayEffectComponent.h"
#include "GameplayEffectComponents/CustomCanApplyGameplayEffectComponent.h"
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
	// Must match FTerEquipmentEffectRow::GetDescriptionArgumentNames in TerItemRowData.cpp.
	constexpr int32 ValueArgumentIndex = 0;
	constexpr int32 DurationArgumentIndex = 1;
	constexpr int32 MaxStackArgumentIndex = 2;
	constexpr int32 EventArgumentIndex = 3;
	constexpr int32 DescriptionArgumentCount = 4;
	static_assert(EventArgumentIndex + 1 == DescriptionArgumentCount);

	FFormatNamedArguments GetDescriptionArguments(const FTerEquipmentEffectDefinition& Entry,
	                                              const UTerEquipmentEffectRegistry& Registry)
	{
		FFormatNamedArguments Arguments;
		const auto Names = FTerEquipmentEffectRow::GetDescriptionArgumentNames();
		const auto* Registration = Registry.Effects.Find(Entry.EffectTag);
		Arguments.Add(Names[ValueArgumentIndex], Registration
		                             ? Registration->FormatValue(Entry.Magnitude)
		                             : FText::AsNumber(Entry.Magnitude));
		if (!TerEquipmentEffects::IsEventEffect(Entry.Timing)) return Arguments;
		const FText* EventName = Registry.EventDisplayNames.Find(Entry.EventTag);
		if (EventName && !EventName->IsEmpty()) Arguments.Add(Names[EventArgumentIndex], *EventName);
		if ((Entry.Timing == ETerEquipmentEffectTiming::EventDuration || Entry.Timing == ETerEquipmentEffectTiming::EventStack) &&
			FMath::IsFinite(Entry.Duration.Seconds) && Entry.Duration.Seconds > 0.0f)
		{
			Arguments.Add(Names[DurationArgumentIndex], Entry.Duration.Seconds);
		}
		UClass* EffectClass = Entry.ResolvedEffectClass.Get();
		if (!EffectClass && Registration) EffectClass = Registration->EffectClass.Get();
		const UGameplayEffect* GE = EffectClass ? EffectClass->GetDefaultObject<UGameplayEffect>() : nullptr;
		if (!GE) return Arguments;
		if (Entry.Timing == ETerEquipmentEffectTiming::EventStack && GE->GetStackLimitCount() > 0)
		{
			Arguments.Add(Names[MaxStackArgumentIndex], GE->GetStackLimitCount());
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

#if WITH_EDITOR
	void ValidateEffect(const UGameplayEffect& Effect, const FTerEquipmentEffectDefinition& Entry,
		FGameplayTag SetByCallerTag, TArray<FString>& Errors)
	{
		using namespace TerEquipmentValidation;
		const FString GEPath = Entry.SourceLabel + TEXT(".EffectClass[") + Effect.GetPathName() + TEXT("]");
		auto Check = [&](bool Invalid, const FString& Field, const FString& Description,
			const FString& Current = FString(), const FString& Required = FString())
		{
			if (Invalid) Errors.Add(Message(GEPath + TEXT(".") + Field, Description, Current, Required));
		};
		const auto* ComponentsProperty = FindFProperty<FArrayProperty>(UGameplayEffect::StaticClass(), TEXT("GEComponents"));
		const auto* ComponentProperty = ComponentsProperty ? CastField<FObjectPropertyBase>(ComponentsProperty->Inner) : nullptr;
		bool bHasOngoingConditions = false;
		Check(!ComponentProperty, TEXT("GEComponents"), TEXT("컴포넌트 정보를 검사할 수 없음"));
		if (ComponentProperty)
		{
			FScriptArrayHelper Components(ComponentsProperty, ComponentsProperty->ContainerPtrToValuePtr<void>(&Effect));
			for (int32 Index = 0; Index < Components.Num(); ++Index)
			{
				const UObject* Component = ComponentProperty->GetObjectPropertyValue(Components.GetRawPtr(Index));
				const FString Field = FString::Printf(TEXT("GEComponents[%d]"), Index);
				if (Component && Component->GetClass() == UTargetTagRequirementsGameplayEffectComponent::StaticClass() && Entry.Timing == ETerEquipmentEffectTiming::TagConditional)
				{
					const auto* Requirements = CastChecked<UTargetTagRequirementsGameplayEffectComponent>(Component);
					Check(!Requirements->ApplicationTagRequirements.IsEmpty(), Field + TEXT(".ApplicationTagRequirements"), TEXT("조건부 효과에는 적용 조건을 사용할 수 없음"), TEXT("nonempty"), TEXT("empty"));
					Check(!Requirements->RemovalTagRequirements.IsEmpty(), Field + TEXT(".RemovalTagRequirements"), TEXT("조건부 효과에는 제거 조건을 사용할 수 없음"), TEXT("nonempty"), TEXT("empty"));
					bHasOngoingConditions |= !Requirements->OngoingTagRequirements.IsEmpty();
				}
				// Event-only: apply conditions skip the event without spending cooldown.
				else if (Component && Component->GetClass() == UCustomCanApplyGameplayEffectComponent::StaticClass())
					Check(!TerEquipmentEffects::IsEventEffect(Entry.Timing), Field, TEXT("적용 조건은 이벤트 효과에서만 사용할 수 있음"), UEnum::GetValueAsString(Entry.Timing), TEXT("EventDuration / EventInstant / EventStack"));
				else Check(!Component || (Component->GetClass() != UAssetTagsGameplayEffectComponent::StaticClass() && Component->GetClass() != UTargetTagsGameplayEffectComponent::StaticClass()), Field,
					TEXT("이 Timing에서 지원하지 않는 컴포넌트"), GetNameSafe(Component ? Component->GetClass() : nullptr), TEXT("AssetTags / TargetTags / CustomCanApply"));
			}
		}
		Check(Entry.Timing == ETerEquipmentEffectTiming::TagConditional && !bHasOngoingConditions, TEXT("OngoingTagRequirements"), TEXT("조건부 효과에 지속 조건이 필요함"));
		const bool bStack = Entry.Timing == ETerEquipmentEffectTiming::EventStack;
		EGameplayEffectDurationType RequiredDuration = Effect.DurationPolicy;
		switch (Entry.Timing)
		{
		case ETerEquipmentEffectTiming::Persistent:
		case ETerEquipmentEffectTiming::TagConditional: RequiredDuration = EGameplayEffectDurationType::Infinite; break;
		case ETerEquipmentEffectTiming::EventInstant: RequiredDuration = EGameplayEffectDurationType::Instant; break;
		case ETerEquipmentEffectTiming::EventDuration:
		case ETerEquipmentEffectTiming::EventStack: RequiredDuration = EGameplayEffectDurationType::Infinite; break;
		default: break; // Timing itself is reported by ValidateEntry.
		}
		Check(Effect.DurationPolicy == EGameplayEffectDurationType::HasDuration || Effect.DurationPolicy != RequiredDuration,
			TEXT("DurationPolicy"), TEXT("Timing에 맞는 기간 형식이 필요함; 지속시간은 효과 row의 Duration에서 정함"),
			UEnum::GetValueAsString(Effect.DurationPolicy), UEnum::GetValueAsString(RequiredDuration));
		const auto RequiredStacking = bStack ? EGameplayEffectStackingType::AggregateBySource : EGameplayEffectStackingType::None;
		Check(Effect.GetStackingType() != RequiredStacking, TEXT("StackingType"), TEXT("Timing에 맞는 스택 형식이 필요함"), UEnum::GetValueAsString(Effect.GetStackingType()), UEnum::GetValueAsString(RequiredStacking));
		if (bStack)
		{
			Check(Effect.GetStackLimitCount() < 1, TEXT("StackLimitCount"), TEXT("스택 상한이 너무 작음"), LexToString(Effect.GetStackLimitCount()), TEXT(">= 1"));
			Check(Effect.GetStackExpirationPolicy() != EGameplayEffectStackingExpirationPolicy::ClearEntireStack, TEXT("StackExpirationPolicy"), TEXT("기간 만료 때 전체 스택을 제거해야 함"), UEnum::GetValueAsString(Effect.GetStackExpirationPolicy()), TEXT("ClearEntireStack"));
			Check(Effect.StackDurationRefreshPolicy != EGameplayEffectStackingDurationPolicy::RefreshOnSuccessfulApplication,
				TEXT("StackDurationRefreshPolicy"), TEXT("새 스택 적용 때 마지막 지속시간으로 갱신해야 함"),
				UEnum::GetValueAsString(Effect.StackDurationRefreshPolicy), TEXT("RefreshOnSuccessfulApplication"));
			Check(Effect.bClearStackOnOverflow, TEXT("bClearStackOnOverflow"), TEXT("장비 스택 소유권을 유지해야 함"), TEXT("true"), TEXT("false"));
			Check(!Effect.OverflowEffects.IsEmpty(), TEXT("OverflowEffects"), TEXT("초과 효과를 지원하지 않음"), LexToString(Effect.OverflowEffects.Num()), TEXT("0"));
		}
		if (Effect.DurationPolicy != EGameplayEffectDurationType::Instant)
		{
			Check(!Effect.Period.IsStatic(), TEXT("Period"), TEXT("곡선 없는 상수 주기가 필요함"), TEXT("curve"), TEXT("constant 0"));
			Check(Effect.Period.GetValueAtLevel(1.0f) != 0.0f, TEXT("Period"), TEXT("주기 효과를 지원하지 않음"), LexToString(Effect.Period.GetValueAtLevel(1.0f)), TEXT("0"));
		}
		Check(!Effect.Executions.IsEmpty(), TEXT("Executions"), TEXT("Execution을 지원하지 않음"), LexToString(Effect.Executions.Num()), TEXT("0"));
		for (int32 Index = 0; Index < Effect.Modifiers.Num(); ++Index)
		{
			const auto& Modifier = Effect.Modifiers[Index];
			const FString Field = FString::Printf(TEXT("Modifiers[%d]"), Index);
			Check(!Modifier.Attribute.IsValid(), Field + TEXT(".Attribute"), TEXT("유효한 Attribute가 필요함"));
			const bool bSetByCaller = Modifier.ModifierMagnitude.GetMagnitudeCalculationType() == EGameplayEffectMagnitudeCalculation::SetByCaller;
			Check(!bSetByCaller, Field + TEXT(".ModifierMagnitude"), TEXT("수정자 크기 형식이 다름"), UEnum::GetValueAsString(Modifier.ModifierMagnitude.GetMagnitudeCalculationType()), TEXT("SetByCaller"));
			if (bSetByCaller) Check(Modifier.ModifierMagnitude.GetSetByCallerFloat().DataTag != SetByCallerTag, Field + TEXT(".DataTag"), TEXT("레지스트리의 SetByCallerTag와 다름"), Modifier.ModifierMagnitude.GetSetByCallerFloat().DataTag.ToString(), SetByCallerTag.ToString());
		}
	}

	void ValidateEntry(const FTerEquipmentEffectDefinition& Entry, const UTerEquipmentEffectRegistry* Registry,
		TArray<FString>& Errors, TArray<FString>& Warnings, bool bHasMagnitudeData)
	{
		using namespace TerEquipmentValidation;
		auto Check = [&](bool Invalid, const TCHAR* Field, const TCHAR* Description, const FString& Current = FString(), const FString& Required = FString())
		{
			if (Invalid) Errors.Add(Message(Entry.SourceLabel + TEXT(".") + Field, Description, Current, Required));
		};
		const bool bEvent = TerEquipmentEffects::IsEventEffect(Entry.Timing);
		Check(!bEvent && Entry.Timing != ETerEquipmentEffectTiming::Persistent && Entry.Timing != ETerEquipmentEffectTiming::TagConditional, TEXT("Timing"), TEXT("지원하지 않는 Timing"), UEnum::GetValueAsString(Entry.Timing), TEXT("Persistent / TagConditional / EventDuration / EventInstant / EventStack"));
		Check(Entry.Target != ETerEquipmentEffectTarget::Self && Entry.Target != ETerEquipmentEffectTarget::EventTarget, TEXT("Target"), TEXT("지원하지 않는 Target"), UEnum::GetValueAsString(Entry.Target), TEXT("Self / EventTarget"));
		Check(bEvent && !Entry.EventTag.IsValid(), TEXT("EventTag"), TEXT("이벤트 효과에 이벤트 태그가 필요함"));
		Check(!bEvent && Entry.Target != ETerEquipmentEffectTarget::Self, TEXT("Target"), TEXT("지속 효과는 자신에게 적용해야 함"), UEnum::GetValueAsString(Entry.Target), TEXT("Self"));
		Check(!bEvent && Entry.EventTag.IsValid(), TEXT("EventTag"), TEXT("지속 효과는 이벤트 태그를 사용할 수 없음"), Entry.EventTag.ToString(), TEXT("None"));
		Check(!bEvent && !Entry.EventTagConditions.IsEmpty(), TEXT("EventTagConditions"), TEXT("지속 효과는 이벤트 조건을 사용할 수 없음"));
		Check(!bEvent && Entry.bMatchEquippedBurstNumber, TEXT("bMatchEquippedBurstNumber"), TEXT("지속 효과는 장착 번호 조건을 사용할 수 없음"));
		Check(!Registry, TEXT("EffectRegistry"), TEXT("효과 레지스트리가 지정되지 않음"));
		if (!bHasMagnitudeData) return; // Missing row fields are unknown, not default-valued authoring errors.
		Check(!Entry.EffectTag.IsValid(), TEXT("EffectTag"), TEXT("효과 태그가 지정되지 않음"));
		Check(!FMath::IsFinite(Entry.Magnitude), TEXT("Magnitude"), TEXT("유한한 값이 필요함"), LexToString(Entry.Magnitude), TEXT("finite"));
		const float Duration = Entry.Duration.Seconds;
		const float Cooldown = Entry.Cooldown.Seconds;
		Check(!FMath::IsFinite(Duration), TEXT("Duration"), TEXT("유한한 값이 필요함"), LexToString(Duration), TEXT("finite"));
		Check(Entry.Timing == ETerEquipmentEffectTiming::EventDuration && Duration <= 0.0f, TEXT("Duration"), TEXT("EventDuration은 양의 지속시간이 필요함"), LexToString(Duration), TEXT("> 0"));
		Check(Entry.Timing == ETerEquipmentEffectTiming::EventStack && Duration < 0.0f, TEXT("Duration"), TEXT("EventStack은 음수 지속시간을 사용할 수 없음"), LexToString(Duration), TEXT(">= 0"));
		// Shared stacks refresh through GAS, so only the world clock can time them.
		Check(Entry.Timing == ETerEquipmentEffectTiming::EventStack && Entry.Duration.Basis != ETerTimeBasis::World, TEXT("Duration.Basis"), TEXT("EventStack은 World 시간만 지원함"), UEnum::GetValueAsString(Entry.Duration.Basis), TEXT("World"));
		if ((Entry.Timing == ETerEquipmentEffectTiming::Persistent || Entry.Timing == ETerEquipmentEffectTiming::TagConditional || Entry.Timing == ETerEquipmentEffectTiming::EventInstant) && Duration != 0.0f)
			Warnings.Add(Message(Entry.SourceLabel + TEXT(".Duration"), TEXT("이 Timing의 지속시간은 0이어야 함"), LexToString(Duration), TEXT("0")));
		Check(!FMath::IsFinite(Cooldown), TEXT("Cooldown"), TEXT("유한한 값이 필요함"), LexToString(Cooldown), TEXT("finite"));
		Check(Cooldown < 0.0f, TEXT("Cooldown"), TEXT("음수 대기 시간은 사용할 수 없음"), LexToString(Cooldown), TEXT(">= 0"));
		Check(!bEvent && Cooldown != 0.0f, TEXT("Cooldown"), TEXT("지속 효과는 대기 시간을 사용할 수 없음"), LexToString(Cooldown), TEXT("0"));
		if (!Registry) return;
		Registry->CollectRegistrationErrors(Entry.EffectTag, Entry.SourceLabel, Errors);
		const auto* Registration = Registry->Effects.Find(Entry.EffectTag);
		if (Registration && Registration->EffectClass) ValidateEffect(*Registration->EffectClass->GetDefaultObject<UGameplayEffect>(), Entry, Registration->SetByCallerTag, Errors);
	}
#endif

}

#if WITH_EDITOR
void TerEquipmentEffects::CollectEffectShapeErrors(const UGameplayEffect& Effect, FGameplayTag SetByCallerTag,
	const FString& Path, TArray<FString>& Errors)
{
	FTerEquipmentEffectDefinition Entry;
	Entry.SourceLabel = Path;
	Entry.Timing = Effect.GetStackingType() == EGameplayEffectStackingType::AggregateBySource ? ETerEquipmentEffectTiming::EventStack
		: Effect.FindComponent<UTargetTagRequirementsGameplayEffectComponent>() ? ETerEquipmentEffectTiming::TagConditional
		: Effect.DurationPolicy == EGameplayEffectDurationType::Instant ? ETerEquipmentEffectTiming::EventInstant
		: ETerEquipmentEffectTiming::Persistent; // Infinite supports both Persistent and EventDuration; HasDuration fails validation.
	TerEquipmentEffectSourcePrivate::ValidateEffect(Effect, Entry, SetByCallerTag, Errors);
}
#endif

FTerEquipmentEffectDefinition FTerEquipmentEffectDefinition::FromRow(
	const FTerEquipmentEffectEntry& Entry, const FTerEquipmentEffectRow& Row)
{
	return FromRow(Entry, Row, FString::Printf(TEXT("%s row '%s'"),
		*GetPathNameSafe(Entry.MagnitudeRow.DataTable), *Entry.MagnitudeRow.RowName.ToString()));
}

FTerEquipmentEffectDefinition FTerEquipmentEffectDefinition::FromRow(
	const FTerEquipmentEffectEntry& Entry, const FTerEquipmentEffectRow& Row, FString SourceLabel)
{
	FTerEquipmentEffectDefinition Result;
	Result.Timing = Entry.Timing;
	Result.Target = Entry.Target;
	Result.EventTag = Entry.EventTag;
	Result.EventTagConditions = Entry.EventTagConditions;
	Result.bMatchEquippedBurstNumber = Entry.bMatchEquippedBurstNumber;
	Result.EffectTag = Row.EffectTag;
	Result.Magnitude = Row.Magnitude;
	// Item rows keep plain seconds on the world clock.
	Result.Duration = {Row.Duration, ETerTimeBasis::World};
	Result.Cooldown = {Row.CooldownSeconds, ETerTimeBasis::World};
	Result.Description = Row.Description;
	Result.SourceLabel = MoveTemp(SourceLabel);
	return Result;
}

bool FTerEquipmentEffectSource::BuildEffectSpecs(UAbilitySystemComponent& AbilitySystem,
	UObject* SourceObject, TArray<FGameplayEffectSpecHandle>& OutSpecs, FString& OutError)
{
	using namespace TerEquipmentValidation;
	OutSpecs.Reset();
	FGameplayEffectContextHandle EffectContext = AbilitySystem.MakeEffectContext();
	EffectContext.AddSourceObject(SourceObject);
	for (auto& Entry : Effects)
	{
		const bool bDuration = Entry.Timing == ETerEquipmentEffectTiming::EventDuration;
		const bool bStack = Entry.Timing == ETerEquipmentEffectTiming::EventStack;
		const float Duration = Entry.Duration.Seconds;
		if ((bDuration && (!FMath::IsFinite(Duration) || Duration <= 0.0f)) ||
			(bStack && (!FMath::IsFinite(Duration) || Duration < 0.0f)))
		{
			OutError = Message(Entry.SourceLabel + TEXT(".Duration"),
				TEXT("이벤트 효과의 지속시간이 올바르지 않음"), LexToString(Duration),
				bDuration ? TEXT("finite > 0") : TEXT("finite >= 0"));
			OutSpecs.Reset(); return false;
		}
		if (!EffectRegistry)
		{
			OutError = Message(Entry.SourceLabel + TEXT(".EffectRegistry"), TEXT("효과 레지스트리가 지정되지 않음"));
			OutSpecs.Reset(); return false;
		}
		const auto* Registration = EffectRegistry->Effects.Find(Entry.EffectTag);
		if (!Registration || !Registration->EffectClass)
		{
			OutError = RegistryMessage(Entry.SourceLabel, EffectRegistry, Entry.EffectTag,
				Registration ? TEXT(".EffectClass") : TEXT(""),
				Registration ? TEXT("GE 클래스가 지정되지 않음") : TEXT("레지스트리에 등록되지 않음"));
			OutSpecs.Reset(); return false;
		}
		Entry.ResolvedEffectClass = Registration->EffectClass;
		Entry.ResolvedSetByCallerTag = Registration->SetByCallerTag;
		const auto& Modifiers = Registration->EffectClass->GetDefaultObject<UGameplayEffect>()->Modifiers;
		for (int32 Index = 0; Index < Modifiers.Num(); ++Index)
		{
			const auto& Modifier = Modifiers[Index];
			if (Entry.Target == ETerEquipmentEffectTarget::Self && !AbilitySystem.HasAttributeSetForAttribute(Modifier.Attribute))
			{
				OutError = Message(Entry.SourceLabel + FString::Printf(TEXT(".EffectClass.Modifiers[%d].Attribute"), Index), FString::Printf(TEXT("소유자 ASC %s에 AttributeSet이 없음: %s"), *GetNameSafe(AbilitySystem.GetOwner()), *Modifier.Attribute.GetName()));
				OutSpecs.Reset(); return false;
			}
		}
		if (TerEquipmentEffects::IsEventEffect(Entry.Timing)) continue;
		auto Spec = AbilitySystem.MakeOutgoingSpec(Entry.ResolvedEffectClass, 1.0f, EffectContext);
		if (!Spec.IsValid())
		{
			OutError = Message(Entry.SourceLabel + TEXT(".EffectClass"), TEXT("효과 spec을 만들 수 없음"));
			OutSpecs.Reset(); return false;
		}
		Spec.Data->SetSetByCallerMagnitude(Entry.ResolvedSetByCallerTag, Entry.Magnitude);
		OutSpecs.Add(MoveTemp(Spec));
	}
	return true;
}

bool FTerEquipmentEffectSource::ValidateEventEffectTarget(const FTerEquipmentEffectDefinition& Entry,
	UAbilitySystemComponent& TargetASC, FString& OutError) const
{
	using namespace TerEquipmentValidation;
	if (!Entry.ResolvedEffectClass)
	{
		OutError = Message(Entry.SourceLabel + TEXT(".EffectClass"), TEXT("장착 때 해석된 GE 클래스가 없음"));
		return false;
	}
	if (Entry.Target == ETerEquipmentEffectTarget::EventTarget)
	{
		const auto& Modifiers = Entry.ResolvedEffectClass->GetDefaultObject<UGameplayEffect>()->Modifiers;
		for (int32 Index = 0; Index < Modifiers.Num(); ++Index)
		{
			if (!TargetASC.HasAttributeSetForAttribute(Modifiers[Index].Attribute))
			{
				OutError = Message(Entry.SourceLabel + FString::Printf(TEXT(".EffectClass.Modifiers[%d].Attribute"), Index),
					FString::Printf(TEXT("이벤트 대상 ASC %s에 AttributeSet이 없음: %s"), *GetNameSafe(TargetASC.GetOwner()), *Modifiers[Index].Attribute.GetName()));
				return false;
			}
		}
	}
	return true;
}

bool FTerEquipmentEffectSource::BuildEventEffectSpec(const FTerEquipmentEffectDefinition& Entry,
	UAbilitySystemComponent& SourceASC, UAbilitySystemComponent& TargetASC, UObject* SourceObject,
	FGameplayEffectSpecHandle& OutSpec, FString& OutError) const
{
	using namespace TerEquipmentValidation;
	OutSpec = FGameplayEffectSpecHandle();
	if (!ValidateEventEffectTarget(Entry, TargetASC, OutError))
	{
		return false;
	}

	FGameplayEffectContextHandle Context = SourceASC.MakeEffectContext();
	Context.AddSourceObject(SourceObject);
	OutSpec = SourceASC.MakeOutgoingSpec(Entry.ResolvedEffectClass, 1.0f, Context);
	if (!OutSpec.IsValid())
	{
		OutError = Message(Entry.SourceLabel + TEXT(".EffectClass"), TEXT("이벤트 효과 spec을 만들 수 없음"));
		return false;
	}
	OutSpec.Data->SetSetByCallerMagnitude(Entry.ResolvedSetByCallerTag, Entry.Magnitude);
	// Player/Real durations stay infinite in GAS; the runtime starts a TimeControl timer after apply.
	if ((Entry.Timing == ETerEquipmentEffectTiming::EventDuration ||
		Entry.Timing == ETerEquipmentEffectTiming::EventStack) && Entry.Duration.Seconds > 0.0f
		&& Entry.Duration.Basis == ETerTimeBasis::World)
	{
		OutSpec.Data->SetDuration(Entry.Duration.Seconds, true);
	}
	return true;
}

#if WITH_EDITOR
EDataValidationResult FTerEquipmentEffectSource::ValidateData(FDataValidationContext& Context, bool bHasMagnitudeData) const
{
	EDataValidationResult Result = EDataValidationResult::Valid;
	FString Error;
	for (const FTerEquipmentEffectDefinition& Entry : Effects)
	{
		if (SetTag.IsValid() && Entry.bMatchEquippedBurstNumber)
		{
			Context.AddError(FText::FromString(TerEquipmentValidation::Message(Entry.SourceLabel + TEXT(".bMatchEquippedBurstNumber"), TEXT("세트 단계에는 장착 번호 조건을 사용할 수 없음"))));
			Result = EDataValidationResult::Invalid;
		}
		TArray<FString> Errors;
		TArray<FString> Warnings;
		TerEquipmentEffectSourcePrivate::ValidateEntry(Entry, EffectRegistry, Errors, Warnings, bHasMagnitudeData);
		for (const FString& Warning : Warnings) Context.AddWarning(FText::FromString(Warning));
		Result = CombineDataValidationResults(Result, TerEquipmentValidation::Report(Context, Errors));
		if (bHasMagnitudeData && EffectRegistry && !Entry.Description.IsEmpty())
		{
			const auto Arguments = TerEquipmentEffectSourcePrivate::GetDescriptionArguments(
				Entry, *EffectRegistry);
			TArray<FString> Names;
			FTextFormat(Entry.Description).GetFormatArgumentNames(Names);
			for (const FString& Name : Names)
			{
				bool bKnown = false;
				for (const FString& Known : FTerEquipmentEffectRow::GetDescriptionArgumentNames())
				{
					bKnown |= Name.Equals(Known, ESearchCase::CaseSensitive);
				}
				if (!bKnown || !Arguments.Contains(Name))
				{
					Context.AddWarning(FText::FromString(TerEquipmentValidation::Message(Entry.SourceLabel + TEXT(".Description"),
						FString::Printf(TEXT("인자 %s를 빈 값으로 표시함: %s"), *Name, bKnown ? TEXT("이 효과에서 사용할 수 없음") : TEXT("알 수 없는 인자")))));
				}
			}
		}
	}
	for (int32 Index = 0; Index < PassiveAbilities.Num(); ++Index)
	{
		using namespace TerEquipmentValidation;
		const FString Location = SourceLabel + FString::Printf(TEXT(".PassiveAbilities[%d]"), Index);
		const auto& Ability = PassiveAbilities[Index];
		UClass* Class = Ability.LoadSynchronous(); // Editor authoring only.
		if (!Class)
		{
			Context.AddError(FText::FromString(Message(Location, TEXT("패시브 클래스가 지정되지 않았거나 로드할 수 없음"), Ability.ToString(), TEXT("EquipmentPassive class"))));
			Result = EDataValidationResult::Invalid;
			continue;
		}
		if (Class->HasAnyClassFlags(CLASS_Abstract))
		{
			Context.AddError(FText::FromString(Message(Location, TEXT("abstract 패시브 클래스를 사용할 수 없음"), Class->GetPathName(), TEXT("concrete class"))));
			Result = EDataValidationResult::Invalid;
		}
		const auto* CDO = Class->GetDefaultObject<UTerGameplayAbility_EquipmentPassive>();
		Error.Reset();
		TArray<FString> SourceErrors;
		if (!CDO->ValidateEquipmentData(ItemRowName, SetTag, Error))
		{
			Error.ParseIntoArrayLines(SourceErrors, true);
			Result = EDataValidationResult::Invalid;
		}
		FDataValidationContext AbilityContext(Context.WasAssetLoadedForValidation(), Context.GetValidationUsecase(), Context.GetAssociatedExternalObjects(), Context.GetMessageLogName());
		Result = CombineDataValidationResults(Result, CDO->IsDataValid(AbilityContext));
		TArray<FText> Warnings, DataErrors;
		AbilityContext.SplitIssues(Warnings, DataErrors);
		for (const auto& Warning : Warnings) Context.AddWarning(FText::FromString(Message(Location, Warning.ToString())));
		for (const auto& DataError : DataErrors) SourceErrors.AddUnique(DataError.ToString());
		for (const auto& Line : SourceErrors) Context.AddError(FText::FromString(Message(Location, Line)));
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
	for (const FTerEquipmentEffectDefinition& Entry : Effects)
	{
		// Preview sources need only a vocabulary lookup; committed sources retain their resolved GE data.
		if (!EffectRegistry || !EffectRegistry->Effects.Contains(Entry.EffectTag)) continue;
		FTerItemInfoRow& Info = OutRows.AddDefaulted_GetRef();
		Info.KeyTag = Entry.EffectTag;
		const FTerEquipmentEffectRegistration* Registration = EffectRegistry->Effects.Find(Entry.EffectTag);
		UClass* EffectClass = Entry.ResolvedEffectClass.Get();
		if (!EffectClass && Registration)
		{
			EffectClass = Registration->EffectClass.Get();
		}
		const UGameplayEffect* Effect = EffectClass ? EffectClass->GetDefaultObject<UGameplayEffect>() : nullptr;
		Info.bIsAttributeEffect = Entry.Timing == ETerEquipmentEffectTiming::Persistent
			&& Effect && !Effect->Modifiers.IsEmpty();
		Info.Label = EffectRegistry->GetEffectDisplayName(Entry.EffectTag);
		Info.Value = Registration ? Registration->FormatValue(Entry.Magnitude) : FText::AsNumber(Entry.Magnitude);
		Info.bUseDescription = !Entry.Description.IsEmpty();
		if (Info.bUseDescription)
		{
			Info.Description = TerEquipmentEffectSourcePrivate::FormatDescription(Entry.Description,
				TerEquipmentEffectSourcePrivate::GetDescriptionArguments(Entry, *EffectRegistry));
			if (!Info.Description.IsEmpty() && Registration && !Registration->DisplayName.IsEmpty()) Info.Description = FText::Format(
				NSLOCTEXT("TerItemInfo", "NamedEffectDescription", "{0}: {1}"),
				Registration->DisplayName, Info.Description);
		}
	}
}
