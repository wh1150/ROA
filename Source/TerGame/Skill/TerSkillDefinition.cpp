#include "Skill/TerSkillDefinition.h"

#include "GameplayEffect.h"
#include "Skill/TerSkillGameplayEffects.h"
#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#include UE_INLINE_GENERATED_CPP_BY_NAME(TerSkillDefinition)

FText UTerSkillDefinition::GetFormattedDescription() const
{
	FFormatOrderedArguments Arguments;
	for (const float Value : ParameterValues) Arguments.Add(FText::AsNumber(Value));
	return FText::Format(Description, Arguments);
}

bool UTerSkillDefinition::ValidateDescription(const FText& InDescription, const int32 NumValues, FString& OutError)
{
	OutError.Reset();
	const FTextFormat Format(InDescription);
	if (!Format.IsValid())
	{
		OutError = TEXT("description is not a valid text format.");
		return false;
	}
	TArray<FString> Names;
	Format.GetFormatArgumentNames(Names);
	for (const FString& Name : Names)
	{
		int32 Index = INDEX_NONE;
		if (!Name.IsNumeric() || !LexTryParseString(Index, *Name) || Index < 0 || Index >= NumValues)
		{
			OutError = FString::Printf(TEXT("description argument {%s} must be an index from 0 to %d."), *Name, NumValues - 1);
			return false;
		}
	}
	return true;
}

bool UTerSkillDefinition::ValidateDefinition(FString& OutError) const
{
	OutError.Reset();
	if (!SkillTag.IsValid() || Price < 0 || !EffectClass)
	{
		OutError = FString::Printf(TEXT("%s: a skill tag, nonnegative price, and one GE are required."), *GetPathName());
		return false;
	}
	const UGameplayEffect* Effect = EffectClass.GetDefaultObject();
	if (EffectClass->HasAnyClassFlags(CLASS_Abstract) || Effect->DurationPolicy != EGameplayEffectDurationType::Infinite ||
		Effect->GetStackingType() != EGameplayEffectStackingType::None)
	{
		OutError = FString::Printf(TEXT("%s: a concrete Infinite GE with StackingType None is required."), *GetPathName());
		return false;
	}
	TArray<FGameplayTag> Order;
	if (!UTerSkillGameplayEffect::GetParameterOrder(EffectClass, Order, OutError))
	{
		OutError = FString::Printf(TEXT("%s: %s"), *GetPathName(), *OutError);
		return false;
	}
	if (ParameterValues.Num() != Order.Num())
	{
		OutError = FString::Printf(TEXT("%s: %s needs %d values in this order: %s. Got %d."), *GetPathName(),
			*EffectClass->GetName(), Order.Num(), *FString::JoinBy(Order, TEXT(", "), [](const FGameplayTag& Tag)
			{
				return Tag.GetTagLeafName().ToString();
			}), ParameterValues.Num());
		return false;
	}
	for (const float Value : ParameterValues)
	{
		if (!FMath::IsFinite(Value))
		{
			OutError = FString::Printf(TEXT("%s: parameter values must be finite."), *GetPathName());
			return false;
		}
	}
	if (!ValidateDescription(Description, ParameterValues.Num(), OutError))
	{
		OutError = FString::Printf(TEXT("%s: %s"), *GetPathName(), *OutError);
		return false;
	}
	return true;
}

#if WITH_EDITOR
EDataValidationResult UTerSkillDefinition::IsDataValid(FDataValidationContext& Context) const
{
	const EDataValidationResult Result = Super::IsDataValid(Context);
	if (!EffectClass)
	{
		// Unimplemented skills are expected while the sheet runs ahead of gameplay: they stay visible and LearnSkill rejects them.
		return Result;
	}
	FString Error;
	if (!ValidateDefinition(Error))
	{
		Context.AddError(FText::FromString(Error));
		return EDataValidationResult::Invalid;
	}
	return Result == EDataValidationResult::Invalid ? Result : EDataValidationResult::Valid;
}
#endif
